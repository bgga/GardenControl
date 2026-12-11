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
DEVICE_ID = "gc-simit1"  # --device-id (protocol 1 test: several simulators can coexist)
BASE = "gardencontrol-sim/" + DEVICE_ID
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
    sim = subprocess.Popen([sim_path, "--port", str(SIM_PORT), "--data", os.path.join(tmp, "data"),
                            "--device-id", DEVICE_ID],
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
        check(any(t.startswith(f"homeassistant/button/{DEVICE_ID}/zone1_start/") for t in topics), "discovery: zone start button")
        state = json.loads(last(seen, BASE + "/state") or "{}")
        check(state.get("mode") == "manual" and state.get("simulated") is True, "state topic: manual, simulated")
        # Protocol 1 (docs/PROTOCOL.md): retained meta with version, boot id and config revision.
        meta_raw = [(p_, r_) for t, p_, r_ in seen if t == BASE + "/meta"]
        meta = json.loads(meta_raw[-1][0]) if meta_raw else {}
        st, info = http("GET", "info")
        check(meta.get("proto") == 1 and meta.get("device_id") == DEVICE_ID, "meta: proto 1 and device id")
        check(len(meta.get("boot_id", "")) == 16 and meta.get("boot_id") == info.get("boot_id"), "meta: boot_id matches GET info")
        check(meta.get("config_revision") == state.get("revision", -1) and meta.get("config_revision", 0) >= 2,
              "meta: config revision equals state revision")
        late = MQTTClient(client_id="gc-it-late")
        await late.connect(f"mqtt://127.0.0.1:{BROKER_PORT}", cleansession=True)
        await late.subscribe([(BASE + "/meta", 1)])
        late_seen = []
        await collect(late, 1.0, late_seen)
        await late.disconnect()
        check(any(t == BASE + "/meta" and r_ for t, _, r_ in late_seen), "meta is retained (late subscriber receives it)")
        check(not any(t.startswith("homeassistant/switch/") for t in topics), "discovery: no relay switches")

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
        res = json.loads(last(seen, BASE + "/cmd_result") or "{}")
        check(res.get("request_id") == "it2" and res.get("proto") == 1 and res.get("boot_id") == meta.get("boot_id"),
              "cmd_result: request_id, proto, boot_id")
        evs = [json.loads(p_) for t, p_, r_ in seen if t == BASE + "/event"]
        check(any(e.get("type") == "zone_started" and e.get("zone_id") == 1 for e in evs), "event stream: zone_started")
        check(not any(r_ for t, p_, r_ in seen if t == BASE + "/event"), "event stream never retained")
        seqs = [e["seq"] for e in evs]
        check(seqs == sorted(seqs) and len(set(seqs)) == len(seqs), "event stream ordered by seq without duplicates")

        # Arming via MQTT refused by default.
        await client.publish(BASE + "/cmd/mode", b"auto", qos=1)
        await collect(client, 1.0, seen)
        check(json.loads(last(seen, BASE + "/cmd_result") or "{}").get("result") == "not_allowed", "MQTT arming refused")

        # STOP via MQTT (JSON with request id, protocol 1).
        t_stop = time.monotonic()
        await client.publish(BASE + "/cmd/stop", json.dumps({"request_id": "it-stop"}).encode(), qos=1)
        await collect(client, 1.0, seen)
        check(json.loads(last(seen, BASE + "/cmd_result") or "{}").get("request_id") == "it-stop", "STOP result echoes request_id")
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
