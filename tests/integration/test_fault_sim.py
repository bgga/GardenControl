"""Fault simulations against the GardenControl SIMULATOR (--outputs 16 --modbus): RS485 module offline
while watering, CRC errors, a module that acknowledges but does not switch, local readback failure,
simulated reboot while watering. Loopback only, no MQTT, no hardware. Prints observations; exit code 1
if a safety expectation fails. Usage: test_fault_sim.py <gc_simulator> <empty data dir> <port>"""
import json
import re
import subprocess
import sys
import time
import urllib.request

SIM, DATA, PORT = sys.argv[1], sys.argv[2], int(sys.argv[3])
fails = []


def http(m, p, body=None, tok=None):
    req = urllib.request.Request(f"http://127.0.0.1:{PORT}/api/v1/{p}", method=m)
    if tok:
        req.add_header("Authorization", "Bearer " + tok)
    data = None
    if body is not None:
        data = json.dumps(body).encode()
        req.add_header("Content-Type", "application/json")
    try:
        with urllib.request.urlopen(req, data=data, timeout=5) as r:
            return r.status, json.loads(r.read() or b"{}")
    except urllib.error.HTTPError as e:
        return e.code, json.loads(e.read() or b"{}")


def expect(cond, what):
    print(("  PASS " if cond else "  FAIL ") + what)
    if not cond:
        fails.append(what)


def out_state(tok, ref):
    s = http("GET", "status", tok=tok)[1]
    return s, next(x for x in s["outputs"] if x["ref"] == ref)["state"]


p = subprocess.Popen([SIM, "--port", str(PORT), "--data", DATA, "--outputs", "16", "--modbus"],
                     stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
code = None
for _ in range(60):
    line = p.stdout.readline()
    m = re.search(r"SETUP CODE: (\S+)", line)
    if m:
        code = m.group(1)
    if "UI:" in line:
        break
tok = http("POST", "auth/setup", {"code": code, "password": "fault-sim-password"})[1]["token"]


def setup_config(master):
    st, c = http("GET", "config", tok=tok)
    cfg = c["config"]
    cfg["master"] = {"enabled": master, "output": {"driver": "local", "channel": 8}, "lead_s": 1, "lag_s": 1}
    cfg["zones"] = [
        {"id": 1, "name": "Local 1", "output": {"driver": "local", "channel": 1}, "default_s": 60, "max_s": 300},
        {"id": 2, "name": "Modbus 1", "output": {"driver": "mb1", "channel": 1}, "default_s": 60, "max_s": 300},
        {"id": 3, "name": "Modbus 2", "output": {"driver": "mb1", "channel": 2}, "default_s": 60, "max_s": 300},
    ]
    return http("PUT", "config", {"expected_revision": c["revision"], "config": cfg}, tok)


def reset_state():
    http("POST", "sim/fault", {"fault": "clear"}, tok)
    http("POST", "stop", {}, tok)
    time.sleep(1.5)
    http("POST", "alarms/ack_all", {}, tok)
    time.sleep(0.3)
    st, r = http("POST", "arm", {"mode": "manual"}, tok)
    return st, r


print("F0: remote zone without a local master valve is rejected")
st, r = setup_config(False)
expect(st == 422 and any(f["code"] == "remote_requires_local_master" for f in r.get("fields", [])),
       f"PUT config without master -> {st} {r.get('fields')}")
st, r = setup_config(True)
expect(st == 200, f"PUT config with local master -> {st}")
st, r = http("POST", "arm", {"mode": "manual"}, tok)
expect(st == 200, f"arm manual -> {st} {r.get('error')}")

print("F1: Modbus module stops answering while its zone waters")
st, r = http("POST", "zones/2/start", {"request_id": "f1", "duration_s": 60}, tok)
expect(st == 200, f"start remote zone -> {st} {r.get('error')}")
time.sleep(3.0)
s, mb = out_state(tok, "mb1:1")
_, mv = out_state(tok, "local:8")
expect(mb == "on" and mv == "on", f"watering: mb1:1={mb}, master local:8={mv}")
http("POST", "sim/fault", {"fault": "write", "channel": 9}, tok)
t0 = time.time()
st, r = http("POST", "stop", {}, tok)
stop_ms = r.get("latency_ms")
_, mv = out_state(tok, "local:8")
expect(mv == "off", f"STOP with module offline: latency {stop_ms} ms, local master off={mv == 'off'}")
expect(stop_ms is not None and stop_ms <= 250, "STOP latency <= 250 ms with the RS485 module offline")
time.sleep(4.0)
s, mb = out_state(tok, "mb1:1")
codes = [a["code"] for a in s["alarms"]]
print(f"  info: after 4 s offline: mode={s['mode']} mb1:1={mb} alarms={codes}")
expect(mb == "unknown", "remote output is UNKNOWN (never shown OFF) while the module is offline")
lat = []
for _ in range(5):
    lat.append(http("POST", "stop", {}, tok)[1].get("latency_ms"))
    time.sleep(0.2)
expect(max(lat) <= 250, f"repeated STOP latency with module offline: {lat} ms")
st, r = http("POST", "arm", {"mode": "manual"}, tok)
expect(st == 409, f"arming refused while the remote output is UNKNOWN -> {st} {r.get('error')}")
http("POST", "sim/fault", {"fault": "clear"}, tok)
time.sleep(3.0)
s, mb = out_state(tok, "mb1:1")
d = http("GET", "diagnostics", tok=tok)[1].get("modbus", {})
print(f"  info: bus restored: mode={s['mode']} mb1:1={mb} coils={d.get('coils')}")
expect(mb == "off", "after the bus returns the relay is switched OFF and confirmed")

print("F2: CRC errors on the bus while idle")
st, r = reset_state()
expect(st == 200, f"re-arm after F1 -> {st} {r.get('error')}")
http("POST", "sim/fault", {"fault": "read", "channel": 9}, tok)
time.sleep(4.0)
s, mb = out_state(tok, "mb1:1")
st, r = http("POST", "zones/2/start", {"request_id": "f2", "duration_s": 30}, tok)
print(f"  info: mode={s['mode']} mb1:1={mb} start -> {st} {r.get('error')}")
expect(st == 409 and r.get("error") == "output_unavailable", "remote zone start refused (output_unavailable) while the module answers with CRC errors")
time.sleep(1.5)
s, mb = out_state(tok, "mb1:1")
_, mv = out_state(tok, "local:8")
expect(mv == "off" and s["mode"] != "fault", f"master valve never opened, no FAULT: master={mv} mode={s['mode']}")
st, r = http("POST", "zones/1/start", {"request_id": "f2-local", "duration_s": 5}, tok)
expect(st == 200, f"local zone still starts while only the RS485 module is faulty -> {st} {r.get('error')}")

print("F3: module acknowledges writes but the relay does not switch (stuck)")
st, r = reset_state()
expect(st == 200, f"re-arm -> {st} {r.get('error')}")
http("POST", "sim/fault", {"fault": "register", "channel": 10}, tok)
st, r = http("POST", "zones/3/start", {"request_id": "f3", "duration_s": 30}, tok)
time.sleep(5.0)
s, mb = out_state(tok, "mb1:2")
_, mv = out_state(tok, "local:8")
print(f"  info: start -> {st}; mode={s['mode']} mb1:2={mb} master={mv} alarms={[a['code'] for a in s['alarms']]}")
expect(mv == "off", "master valve not left open for a zone that never switched on")

print("F4: local output readback (I2C) fails during watering")
st, r = reset_state()
expect(st == 200, f"re-arm -> {st} {r.get('error')}")
st, r = http("POST", "zones/1/start", {"request_id": "f4", "duration_s": 60}, tok)
time.sleep(2.5)
http("POST", "sim/fault", {"fault": "read", "channel": 1}, tok)
time.sleep(5.0)
s, l1 = out_state(tok, "local:1")
print(f"  info: local readback failing: mode={s['mode']} local:1={l1} alarms={[a['code'] for a in s['alarms']]}")
expect(s["mode"] == "fault", "readback failure while watering -> FAULT within ~3 s")

print("F5: simulated reboot during watering")
st, r = reset_state()
expect(st == 200, f"re-arm -> {st} {r.get('error')}")
http("POST", "zones/1/start", {"request_id": "f5", "duration_s": 120}, tok)
time.sleep(2.5)
t0 = time.time()
st, r = http("POST", "sim/reboot", {}, tok)
expect(st == 200 and time.time() - t0 < 1.0, f"simulated reboot answered in {time.time() - t0:.2f} s, physical_local={r.get('physical_local')}")
time.sleep(2.0)
tok = http("POST", "auth/login", {"password": "fault-sim-password"})[1].get("token", tok)
s = http("GET", "status", tok=tok)[1]
on = [x["ref"] for x in s["outputs"] if x["state"] != "off"]
expect(s["mode"] == "disarmed" and not on, f"after reboot: mode={s['mode']}, outputs not off={on}")

d = http("GET", "diagnostics", tok=tok)[1]
print("diagnostics.modbus.worker:", json.dumps(d.get("modbus", {}).get("worker")))
p.terminate()
p.wait(5)
print("RESULT:", "ALL PASS" if not fails else f"{len(fails)} FAILED: {fails}")
sys.exit(1 if fails else 0)
