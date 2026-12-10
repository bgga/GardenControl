#!/usr/bin/env python3
"""End-to-end MQTT test: isolated amqtt broker + GardenControl simulator, both on 127.0.0.1.

Run:  .venv-mqtt/bin/python -I tests/integration/test_mqtt_sim.py --sim build-host/simulator/gc_simulator
Never point this at a real broker or device.
"""
import argparse
import asyncio
import json
import os
import re
import socket
import signal
import subprocess
import sys
import tempfile
import time
import urllib.request

from amqtt.client import MQTTClient

BROKER_PORT = 18893
SIM_PORT = 18091
BASE = "gardencontrol-sim/gc-sim01"
PASSWORD = "integration-test-pw"

failures = []


def check(cond, msg):
    print(("  ok   " if cond else "  FAIL ") + msg)
    if not cond:
        failures.append(msg)


def http(method, path, body=None, token=None):
    req = urllib.request.Request(f"http://127.0.0.1:{SIM_PORT}/api/v1/{path}", method=method)
    if token:
        req.add_header("Authorization", "Bearer " + token)
    req.add_header("Content-Type", "application/json")
    data = json.dumps(body).encode() if body is not None else None
    try:
        with urllib.request.urlopen(req, data=data, timeout=5) as r:
            return r.status, json.loads(r.read() or b"{}")
    except urllib.error.HTTPError as e:
        return e.code, json.loads(e.read() or b"{}")


async def collect(client, seconds, sink):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        try:
            m = await client.deliver_message(timeout_duration=max(0.05, end - time.monotonic()))
        except asyncio.TimeoutError:
            break
        if m is None:
            break
        sink.append((m.topic, m.data.decode("utf-8", "replace"), bool(m.publish_packet.retain_flag)))


def last(sink, topic):
    for t, p, _ in reversed(sink):
        if t == topic:
            return p
    return None


async def main(sim_path):
    tmp = tempfile.mkdtemp(prefix="gc-mqtt-it-")
    cfg = os.path.join(tmp, "broker.yaml")
    with open(cfg, "w") as f:
        f.write(f"listeners:\n  default:\n    type: tcp\n    bind: 127.0.0.1:{BROKER_PORT}\n"
                "plugins:\n  amqtt.plugins.authentication.AnonymousAuthPlugin:\n    allow_anonymous: true\n")
    amqtt_bin = os.path.join(os.path.dirname(sys.executable), "amqtt")
    broker = subprocess.Popen([amqtt_bin, "-c", cfg], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    for _ in range(100):  # wait for the broker to listen
        try:
            socket.create_connection(("127.0.0.1", BROKER_PORT), timeout=0.2).close()
            break
        except OSError:
            time.sleep(0.1)
    sim = subprocess.Popen([sim_path, "--port", str(SIM_PORT), "--data", os.path.join(tmp, "data")],
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    try:
        code = None
        t0 = time.monotonic()
        while time.monotonic() - t0 < 5 and code is None:
            line = sim.stdout.readline()
            m = re.search(r"SETUP CODE: (\S+)", line)
            if m:
                code = m.group(1)
        check(code is not None, "simulator printed a setup code")
        time.sleep(0.5)
        st, r = http("POST", "auth/setup", {"code": code, "password": PASSWORD})
        check(st == 200, "admin password set via setup code")
        tok = r.get("token")
        st, r = http("GET", "config", token=tok)
        c = r["config"]
        c["zones"] = [{"id": 1, "name": "Front", "description": "", "type": "sprinkler",
                       "output": {"driver": "local", "channel": 1}, "enabled": True, "default_s": 30, "max_s": 300}]
        st, r = http("PUT", "config", {"expected_revision": r["revision"], "config": c}, tok)
        check(st == 200, "zones configured (MQTT still disabled)")

        client = MQTTClient(client_id="gc-it-observer")
        await client.connect(f"mqtt://127.0.0.1:{BROKER_PORT}", cleansession=True)
        await client.subscribe([("#", 0)])
        seen = []
        # A retained start left on the broker must not fire when the controller (re)connects.
        await client.publish(BASE + "/cmd/zone/1/start", b"PRESS", qos=1, retain=True)
        st, _ = http("POST", "arm", {"mode": "manual"}, tok)
        check(st == 200, "armed manual via web")
        st, r = http("GET", "config", token=tok)
        c = r["config"]
        c["mqtt"].update({"enabled": True, "host": "127.0.0.1", "port": BROKER_PORT})
        st, r = http("PUT", "config", {"expected_revision": r["revision"], "config": c}, tok)
        check(st == 200, "config with MQTT enabled applied")
        await collect(client, 5.0, seen)
        topics = {t for t, _, _ in seen}
        check(last(seen, BASE + "/availability") == "online", "availability online")
        check(any(t.startswith("homeassistant/button/gc-sim01/zone1_start/") for t in topics), "discovery: zone start button")
        check(not any(t.startswith("homeassistant/switch/") for t in topics), "discovery: no relay switches")
        state = json.loads(last(seen, BASE + "/state") or "{}")
        check(state.get("mode") == "manual" and state.get("simulated") is True, "state topic: manual, simulated")
        st, s = http("GET", "status", token=tok)
        check(s["current"] is None, "retained start replayed on connect was ignored")
        st, d = http("GET", "diagnostics", token=tok)
        check(d["mqtt"]["rejected_retained"] >= 1, "retained command counted as rejected")
        # Clearing the retained message (empty payload, delivered live) must not start anything either.
        await client.publish(BASE + "/cmd/zone/1/start", b"", qos=1, retain=True)
        await collect(client, 1.0, seen)
        st, s = http("GET", "status", token=tok)
        check(s["current"] is None, "empty payload ignored")
        check(not any("/cmd/" in t and r_ and p_ for t, p_, r_ in seen if t.startswith(BASE)), "controller never publishes retained commands")

        # Stale timestamp.
        await client.publish(BASE + "/cmd/zone/1/start", json.dumps({"request_id": "it1", "ts": 1000}).encode(), qos=1)
        await collect(client, 1.0, seen)
        check(json.loads(last(seen, BASE + "/cmd_result") or "{}").get("result") == "stale", "stale command rejected")

        # Valid start.
        await client.publish(BASE + "/cmd/zone/1/start", json.dumps({"request_id": "it2", "duration_s": 20}).encode(), qos=1)
        await collect(client, 1.5, seen)
        st, s = http("GET", "status", token=tok)
        check(s["current"] is not None and s["current"]["zone_id"] == 1, "MQTT start runs zone 1")
        zs = json.loads(last(seen, BASE + "/zone/1/state") or "{}")
        check(zs.get("active") is True, "zone state topic shows active")

        # Arming via MQTT refused by default.
        await client.publish(BASE + "/cmd/mode", b"auto", qos=1)
        await collect(client, 1.0, seen)
        check(json.loads(last(seen, BASE + "/cmd_result") or "{}").get("result") == "not_allowed", "MQTT arming refused")

        # STOP via MQTT.
        t_stop = time.monotonic()
        await client.publish(BASE + "/cmd/stop", b"PRESS", qos=1)
        await collect(client, 1.0, seen)
        st, s = http("GET", "status", token=tok)
        check(s["current"] is None and s["mode"] == "disarmed", "MQTT STOP stops and disarms")
        print(f"       STOP round trip observed within {time.monotonic() - t_stop:.2f} s (incl. 1 s collection window)")

        # Unknown / raw relay topics are ignored.
        await client.publish(BASE + "/cmd/relay/1/on", b"1", qos=1)
        await collect(client, 0.7, seen)
        check(json.loads(last(seen, BASE + "/cmd_result") or "{}").get("result") == "unknown_command", "raw relay command rejected")

        # Crash -> LWT offline.
        sim.send_signal(signal.SIGKILL)
        sim.wait(5)
        await collect(client, 3.0, seen)
        # Broker publishes the will only after detecting the dead TCP connection (immediate on RST).
        check(last(seen, BASE + "/availability") == "offline", "LWT offline after simulator crash")
        await client.disconnect()
    finally:
        if sim.poll() is None:
            sim.terminate()
            sim.wait(5)
        broker.terminate()
        broker.wait(5)
    print("\nRESULT:", "PASS" if not failures else f"FAIL ({len(failures)})")
    return 0 if not failures else 1


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--sim", required=True)
    a = ap.parse_args()
    sys.exit(asyncio.run(main(os.path.abspath(a.sim))))
