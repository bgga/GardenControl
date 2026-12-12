#!/usr/bin/env python3
"""Isolated local demo for screenshots (127.0.0.1 only): test MQTT broker, two simulators, a scratch
GardenControl Server serving server/frontend/dist (run `npm run build` first). Never touches the owner's server.

Usage: demo_env.py <empty-scratch-dir>      (run in the background; stop it with TaskStop)
Prints "DEMO READY http://127.0.0.1:18088 admin/demo-admin-password" when ready. gc-simdemo2 is watering zone 1
for 15 min (started through the server, so the progress bar shows); its program starts ~70 min from now
so the "next start" tile is never empty. Seed stats history with seed_demo_runs.py (data shown as demo data).
"""
import atexit
import json
import re
import signal
import subprocess
import sys
import threading
import time
import urllib.error
import urllib.request
from datetime import datetime, timedelta
from http.cookiejar import CookieJar
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
D = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else sys.exit(__doc__)
D.mkdir(parents=True, exist_ok=True)
procs: list[subprocess.Popen] = []


def start(args, env=None, wait=None, name=""):
    p = subprocess.Popen(args, cwd=ROOT, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    procs.append(p)
    found, ev = [], threading.Event()
    log = open(D / f"{name}.log", "w")

    def drain():
        for line in p.stdout:
            log.write(line)
            log.flush()
            if wait and not ev.is_set() and (m := re.search(wait, line)):
                found.append(m.group(1))
                ev.set()

    threading.Thread(target=drain, daemon=True).start()
    if wait:
        ev.wait(30)
    return found[0] if found else None


def http(base, method, path, body=None, token=None, headers=None, opener=None):
    req = urllib.request.Request(base + path, method=method, data=json.dumps(body).encode() if body is not None else None)
    req.add_header("Content-Type", "application/json")
    if token:
        req.add_header("Authorization", "Bearer " + token)
    for k, v in (headers or {}).items():
        req.add_header(k, v)
    try:
        with (opener.open if opener else urllib.request.urlopen)(req, timeout=10) as r:
            return r.status, json.loads(r.read() or b"{}")
    except urllib.error.HTTPError as e:
        return e.code, json.loads(e.read() or b"{}")


def stop(*_):
    for p in procs:
        if p.poll() is None:
            p.terminate()
    sys.exit(0)


signal.signal(signal.SIGTERM, stop)
atexit.register(lambda: [p.terminate() for p in procs if p.poll() is None])

evening = (datetime.now() + timedelta(minutes=70)).replace(second=0, microsecond=0)
evening -= timedelta(minutes=evening.minute % 5)
start([str(ROOT / "scripts/mqtt-test-broker.sh")], name="broker")
time.sleep(2)
sims = {"gc-simdemo1": (18201, "Ogród przedni"), "gc-simdemo2": (18202, "Działka")}
zone_names = [["Trawnik", "Rabaty", "Warzywnik", "Żywopłot"], ["Sad", "Szklarnia", "Trawnik tył"]]
tokens = {}
for i, (dev, (port, _)) in enumerate(sims.items()):
    code = start([str(ROOT / "build-host/simulator/gc_simulator"), "--port", str(port), "--data", str(D / dev),
                  "--device-id", dev], wait=r"SETUP CODE: (\S+)", name=dev)
    base = f"http://127.0.0.1:{port}/api/v1/"
    tok = http(base, "POST", "auth/setup", {"code": code, "password": "demo-sim-password"})[1]["token"]
    st, r = http(base, "GET", "config", token=tok)
    cfg = r["config"]
    cfg["zones"] = [{"id": j + 1, "name": n, "description": "", "output": {"driver": "local", "channel": j + 1},
                     "type": "drip" if n in ("Warzywnik", "Szklarnia") else "sprinkler",
                     "enabled": True, "default_s": 300, "max_s": 1200} for j, n in enumerate(zone_names[i])]
    later = "Przedpołudniowy" if evening.hour < 12 else "Popołudniowy" if evening.hour < 18 else "Wieczorny"
    cfg["programs"] = [{"id": 1, "name": "Poranny" if i == 0 else later, "enabled": True,
                        "weekdays": [1, 2, 3, 4, 5, 6, 7],
                        "start_times": ["05:30"] if i == 0 else [evening.strftime("%H:%M")],
                        "steps": [{"zone_id": z["id"], "duration_s": 600} for z in cfg["zones"]]}]
    cfg["mqtt"].update({"enabled": True, "host": "127.0.0.1", "port": 18883})
    http(base, "PUT", "config", {"expected_revision": r["revision"], "config": cfg}, tok)
    tokens[dev] = http(base, "POST", "auth/tokens", {"name": "server"}, tok)[1]["token"]

env = dict(__import__("os").environ, GC_DATA_DIR=str(D / "server"), GC_MQTT_HOST="127.0.0.1", GC_MQTT_PORT="18883",
           GC_MQTT_BASE_TOPICS="gardencontrol-sim", GC_HTTP_PORT="18088")
code = start([str(ROOT / "scripts/run-server.sh")], env=env, wait=r"SETUP CODE: (\S+)", name="server")
time.sleep(1)
op = urllib.request.build_opener(urllib.request.HTTPCookieProcessor(CookieJar()))
S = "http://127.0.0.1:18088/api/"
r = http(S, "POST", "setup", {"code": code, "username": "admin", "password": "demo-admin-password"}, opener=op)[1]
csrf = {"X-CSRF-Token": r["csrf"]}
time.sleep(2)
for dev, (port, name) in sims.items():
    http(S, "POST", f"devices/{dev}/adopt", {"name": name, "rest_url": f"http://127.0.0.1:{port}", "api_token": tokens[dev]},
         headers=csrf, opener=op)
for dev, flows in (("gc-simdemo1", [14, 6, 3, 8]), ("gc-simdemo2", [10, 2.5, 12])):
    for j, f in enumerate(flows):
        http(S, "PUT", f"devices/{dev}/zones/{j + 1}/meta", {"flow_lpm": f}, headers=csrf, opener=op)
s = http(S, "GET", "settings", opener=op)[1]
s["water_price_per_m3"] = 12.4
http(S, "PUT", "settings", s, headers=csrf, opener=op)
time.sleep(4)
for dev in sims:
    http(S, "POST", f"devices/{dev}/commands", {"command": "arm", "mode": "manual"}, headers=csrf, opener=op)
time.sleep(3.5)
http(S, "POST", "devices/gc-simdemo2/commands", {"command": "zone_start", "object_id": 1, "duration_s": 900},
     headers=csrf, opener=op)
print(f"DEMO READY http://127.0.0.1:18088 admin/demo-admin-password (second program at {evening:%H:%M})", flush=True)
while True:
    time.sleep(3600)
