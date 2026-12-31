#!/usr/bin/env python3
"""End-to-end test of the 4-20 mA sensors (ADR-057): simulator with --sensors-demo and an isolated amqtt broker, both on
127.0.0.1. Walks through adding a probe, a broken wire, saturation, loss and return of the module, an alarm while a zone
waters, STOP, a restart of the controller and an entity removed while MQTT was down.

Run:  .venv-mqtt/bin/python -I tests/integration/test_sensors_sim.py --sim build-host/simulator/gc_simulator
Never point this at a real broker or device.
"""
import argparse
import asyncio
import json
import os
import re
import signal
import socket
import subprocess
import sys
import tempfile
import time
import urllib.error
import urllib.request

from amqtt.client import MQTTClient

BROKER_PORT = 18894
SIM_PORT = 18092
DEVICE_ID = "gc-simsens"
BASE = "gardencontrol-sim/" + DEVICE_ID
ENTITY = f"homeassistant/sensor/{DEVICE_ID}_sensor/%d/config"
PASSWORD = "integration-test-pw"

failures = []


def check(cond, msg):
    print(("  ok   " if cond else "  FAIL ") + msg, flush=True)
    if not cond:
        failures.append(msg)
    return cond


class Sim:
    def __init__(self, path, data):
        self.path, self.data, self.proc, self.token = path, data, None, None

    def start(self, first=False):
        self.proc = subprocess.Popen([self.path, "--port", str(SIM_PORT), "--data", self.data, "--device-id", DEVICE_ID, "--sensors-demo"],
                                     stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        code, t0 = None, time.monotonic()
        while time.monotonic() - t0 < 10:
            line = self.proc.stdout.readline()
            m = re.search(r"SETUP CODE: (\S+)", line)
            code = m.group(1) if m else code
            if "UI:" in line:
                break
        st, r = self.http("POST", "auth/setup", {"code": code, "password": PASSWORD}) if first else self.http("POST", "auth/login", {"password": PASSWORD})
        self.token = r.get("token")
        return st == 200

    def stop(self, sig=signal.SIGTERM):
        if self.proc and self.proc.poll() is None:
            self.proc.send_signal(sig)
            self.proc.wait(10)

    def http(self, method, path, body=None):
        req = urllib.request.Request(f"http://127.0.0.1:{SIM_PORT}/api/v1/{path}", method=method)
        if self.token:
            req.add_header("Authorization", "Bearer " + self.token)
        req.add_header("Content-Type", "application/json")
        try:
            with urllib.request.urlopen(req, data=json.dumps(body).encode() if body is not None else None, timeout=5) as r:
                return r.status, json.loads(r.read() or b"{}")
        except urllib.error.HTTPError as e:
            return e.code, json.loads(e.read() or b"{}")

    def sensors(self):
        return {s["id"]: s for s in self.http("GET", "status")[1].get("sensors", [])}

    def wait(self, pred, timeout=12):
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            s = self.sensors()
            if pred(s):
                return s
            time.sleep(0.2)
        return self.sensors()

    def edit(self, fn):
        _, r = self.http("GET", "config")
        fn(r["config"])
        return self.http("PUT", "config", {"expected_revision": r["revision"], "config": r["config"]})


async def retained(prefix, limit=15, attempts=3):
    """What a newly started Home Assistant would get. amqtt can wait forever when its connection drops, so every
    read has a time limit and a new client; a read changes nothing on the broker, so repeating it is safe."""
    for i in range(attempts):
        task = asyncio.create_task(read_retained(prefix))
        done, _ = await asyncio.wait([task], timeout=limit)
        if done:
            return task.result()
        task.cancel()  # not awaited: the library may swallow the cancellation
        print(f"  info: the test's MQTT client hung for {limit} s (attempt {i + 1} of {attempts})", flush=True)
    raise TimeoutError(f"no answer from the test broker in {attempts} attempts")


async def read_retained(prefix, seconds=1.5):
    c = MQTTClient(client_id=f"gc-it-{time.monotonic_ns()}")
    await c.connect(f"mqtt://127.0.0.1:{BROKER_PORT}", cleansession=True)
    await c.subscribe([(prefix, 0)])
    out, end = {}, time.monotonic() + seconds
    while time.monotonic() < end:
        try:
            m = await c.deliver_message(timeout_duration=max(0.05, end - time.monotonic()))
        except asyncio.TimeoutError:
            break
        if m is not None and m.data[:1] == b"{":  # availability is plain text
            out[m.topic] = json.loads(m.data)
    await c.disconnect()
    return out


async def settle(prefix, pred, timeout=20):
    end = time.monotonic() + timeout
    while True:
        got = await retained(prefix)
        if pred(got) or time.monotonic() > end:
            return got


async def main(sim_path):
    tmp = tempfile.mkdtemp(prefix="gc-sens-it-")
    cfg = os.path.join(tmp, "broker.yaml")
    with open(cfg, "w") as f:
        f.write(f"listeners:\n  default:\n    type: tcp\n    bind: 127.0.0.1:{BROKER_PORT}\n"
                "plugins:\n  amqtt.plugins.authentication.AnonymousAuthPlugin:\n    allow_anonymous: true\n")
    broker = subprocess.Popen([os.path.join(os.path.dirname(sys.executable), "amqtt"), "-c", cfg], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    for _ in range(100):
        try:
            socket.create_connection(("127.0.0.1", BROKER_PORT), timeout=0.2).close()
            break
        except OSError:
            time.sleep(0.1)
    sim = Sim(sim_path, os.path.join(tmp, "data"))
    state = BASE + "/sensor/%d/state"
    try:
        check(sim.start(first=True), "simulator with the sensor demo started")
        s = sim.wait(lambda x: x.get(4, {}).get("state") == "ok")
        check([s[i].get("value") for i in (1, 2, 3, 4)] == [4, 50, 1, 77], f"the four demo sensors: {[s[i].get('value') for i in sorted(s)]}")
        check(s[1].get("mbar") == 4000, "the pressure still has mbar")

        # --- add a probe as the panel does, with MQTT on ---------------------------------------------------------
        def add(c):
            c["sensors"].append({"id": 5, "name": "Gleba trawnik", "type": "soil_moisture", "module": 1, "channel": 5, "value_4ma": 0, "value_20ma": 100,
                                 "alarm_low": 30, "alarm_hysteresis": 5, "zones": [1]})
            c["mqtt"].update({"enabled": True, "host": "127.0.0.1", "port": BROKER_PORT})

        sim.http("POST", "sim/rs485", {"channel": 5, "value": 10400})
        check(sim.edit(add)[0] == 200, "probe added")
        st, r = sim.edit(lambda c: c["sensors"].append({**c["sensors"][4], "id": 6}))
        check(st == 422 and r["fields"][0] == {"path": "sensors[5].channel", "code": "duplicate"}, f"a second sensor on the same input refused: {r.get('fields')}")
        s = sim.wait(lambda x: x.get(5, {}).get("state") == "ok")
        check(s[5].get("value") == 40, "the probe reads 40 %, the refused request changed nothing")
        got = await settle("#", lambda g: (g.get(state % 5) or {}).get("value") == 40 and ENTITY % 5 in g)
        check((got.get(state % 5) or {}).get("value") == 40 and (got.get(ENTITY % 5) or {}).get("device_class") == "moisture", "probe in Home Assistant discovery and on its state topic")

        # --- faults ------------------------------------------------------------------------------------------------
        sim.http("POST", "sim/rs485", {"channel": 2, "value": 0})
        sim.http("POST", "sim/rs485", {"channel": 3, "value": 20000})
        sim.http("POST", "sim/rs485", {"channel": 1, "value": 20000})
        s = sim.wait(lambda x: x[2]["state"] == "open" and x[1]["state"] == "over")
        check(s[2]["state"] == "open" and "value" not in s[2], "broken wire: open, no value")
        check((s[3]["state"], s[3]["quality"], s[3].get("value")) == ("saturated", "limit", 2), "end of the range: saturated with its bound")
        check(s[1]["state"] == "over" and "mbar" not in s[1] and "value" not in s[1], "pressure at 20 mA keeps its old state without a value")
        got = await settle(BASE + "/sensor/+/state", lambda g: (g.get(state % 2) or {}).get("state") == "open")
        check(got[state % 2]["value"] is None and got[state % 2]["quality"] == "none", "MQTT: the broken wire is null, so the entity is unavailable")

        # --- an alarm while zone 1 waters: nothing else changes, STOP works ---------------------------------------
        sim.http("POST", "arm", {"mode": "manual"})
        st, _ = sim.http("POST", "zones/1/start", {"request_id": "s1", "duration_s": 120})
        sim.http("POST", "sim/rs485", {"channel": 5, "value": 6400})  # 15 %
        sim.wait(lambda x: x[5].get("alarm") == "low")
        _, d = sim.http("GET", "status")
        alarms = [(a["code"], a["detail"], a["active"]) for a in d["alarms"]]
        check(("sensor_low", "#5 Gleba trawnik", True) in alarms, f"low alarm raised: {alarms}")
        sim.http("POST", "sim/rs485", {"online": False})
        s = sim.wait(lambda x: x[5]["state"] == "offline")
        check(all(x["state"] == "offline" and "value" not in x for x in s.values()), "module lost: every sensor offline, none shows zero")
        _, d = sim.http("GET", "status")
        check(d["phase"] == "watering" and d["mode"] == "manual", "zone 1 still waters, the mode is unchanged")
        check([a["active"] for a in d["alarms"] if a["code"] == "sensor_low"] == [True], "the alarm stays while the module is silent")
        st, r = sim.http("POST", "stop")
        check(st == 200 and r["latency_ms"] <= 250 and sim.http("POST", "sim/rs485", {"online": False})[1]["physical_local"] == 0,
              f"STOP with the module lost: {r.get('latency_ms')} ms, outputs off")
        sim.http("POST", "sim/rs485", {"online": True})
        sim.http("POST", "sim/rs485", {"channel": 1, "value": 8000})
        s = sim.wait(lambda x: x[5]["state"] == "ok" and x[1]["state"] == "ok")
        check(s[5].get("value") == 15 and s[1].get("mbar") == 4000, "module back: values again")
        _, h = sim.http("GET", "history?limit=100")
        check(sum(e["type"] == "alarm_raised" and e["code"] == "sensor_low" for e in h["events"]) == 1, "the alarm was recorded once")

        # --- restart ------------------------------------------------------------------------------------------------
        before = sim.http("GET", "config")[1]["config"]["sensors"]
        sim.stop(signal.SIGKILL)
        check(sim.start(), "controller restarted after a power loss")
        check(sim.http("GET", "config")[1]["config"]["sensors"] == before, "the sensors are configured exactly as before")
        s = sim.wait(lambda x: x.get(1, {}).get("state") == "ok")
        check(s[1].get("mbar") == 4000 and s[2].get("value") == 50, "they read again without any setup")
        sim.http("POST", "stop")

        # --- a probe, a zone and a program removed while MQTT is down, then another restart ----------------------------
        def add_items(c):
            c["zones"].append({"id": 88, "name": "Gone", "output": {"driver": "local", "channel": 7}, "enabled": True, "default_s": 60, "max_s": 600})
            c["programs"].append({"id": 77, "name": "Gone", "enabled": False, "weekdays": [1], "start_times": ["05:00"],
                                  "steps": [{"zone_id": 88, "duration_s": 60}]})
            c["inputs"][5].update({"function": "rain", "enabled": True})
            c["flow"].update({"enabled": True, "input": 7})

        def drop_items(c):
            c["zones"] = [z for z in c["zones"] if z["id"] != 88]
            c["programs"] = [p for p in c["programs"] if p["id"] != 77]
            c["inputs"][5]["function"] = "none"
            c["flow"]["enabled"] = False

        def items(got):  # everything on the broker about the zone, the program, the rain input and the flow meter
            return sorted(k for k in got if any(x in k for x in ("/zone88_", "/program77_", "/zone/88/", "/program/77/", "/rain/config",
                                                                 "/flow_rate/config", "/flow_total/config", "/flow/state")))

        check(sim.edit(add_items)[0] == 200, "zone, program, rain input and flow meter added")
        got = await settle("#", lambda g: len(items(g)) == 15)
        check(len(items(got)) == 15, f"their entities and states are on the broker ({len(items(got))})")
        others = {k for k in got if k.startswith("homeassistant/")} - set(items(got)) - {ENTITY % 5}
        check(sim.edit(lambda c: c["mqtt"].update({"enabled": False}))[0] == 200, "MQTT off")
        check(sim.edit(lambda c: c["sensors"].pop())[0] == 200, "probe removed")
        check(sim.edit(drop_items)[0] == 200, "zone, program, rain input and flow meter removed")
        got = await retained("#")
        check(ENTITY % 5 in got and len(items(got)) == 15, "the broker still has the removed entities")
        sim.stop()
        sim.start()
        sim.edit(lambda c: c["mqtt"].update({"enabled": True}))
        got = await settle("#", lambda g: ENTITY % 5 not in g and not items(g) and ENTITY % 1 in g)
        check(ENTITY % 5 not in got and state % 5 not in got, "after the restart the entity and its state are cleared")
        check(items(got) == [], f"the same for the zone, the program, the rain input and the flow meter {items(got)}")
        check({k for k in got if k.startswith("homeassistant/")} == others, "every other entity is still there")
        check(ENTITY % 1 in got and (got.get(state % 1) or {}).get("value") == 4, "the other entities are untouched")
    finally:
        sim.stop()
        broker.terminate()
        broker.wait(5)
    print("SENSORS E2E: " + ("PASS" if not failures else f"{len(failures)} FAILED"))
    return 1 if failures else 0


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--sim", required=True)
    sys.exit(asyncio.run(main(ap.parse_args().sim)))
