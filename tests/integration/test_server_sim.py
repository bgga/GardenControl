#!/usr/bin/env python3
"""GardenControl Server end-to-end and failure tests with two real simulators and an isolated broker.

Everything runs on 127.0.0.1: amqtt broker (.venv-mqtt), two simulators (gc-simit1, gc-simit2) and the server
(python -m gcserver). Never point this at a real broker or device.

Run:  .venv-server/bin/python -I tests/integration/test_server_sim.py --sim build-host/simulator/gc_simulator
"""
from __future__ import annotations

import argparse
import asyncio
import json
import os
import re
import shutil
import signal
import socket
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path

import aiomqtt
import httpx
import jsonschema

ROOT = Path(__file__).resolve().parents[2]
BROKER_PORT = 18903
SERVER_PORT = 18190
SIMS = {"gc-simit1": 18101, "gc-simit2": 18102}
BASE = "gardencontrol-sim"
SIM_PW = "integration-test-pw"
ADMIN_PW = "server-admin-password"

failures: list[str] = []


def check(cond: bool, msg: str) -> bool:
    print(("  ok   " if cond else "  FAIL ") + msg, flush=True)
    if not cond:
        failures.append(msg)
    return cond


def wait_port(port: int, timeout: float = 10) -> bool:
    end = time.time() + timeout
    while time.time() < end:
        try:
            socket.create_connection(("127.0.0.1", port), timeout=0.2).close()
            return True
        except OSError:
            time.sleep(0.1)
    return False


async def until(pred, timeout: float = 10.0, step: float = 0.2):
    end = time.time() + timeout
    last = None
    while time.time() < end:
        last = await pred()
        if last:
            return last
        await asyncio.sleep(step)
    return last


class Proc:
    def __init__(self, name: str, args: list[str], cwd: Path | None = None, env: dict | None = None):
        self.name, self.args, self.cwd, self.env = name, args, cwd, env
        self.p: subprocess.Popen | None = None
        self.lines: list[str] = []

    def start(self, wait_for: str | None = None, timeout: float = 10) -> str | None:
        self.p = subprocess.Popen(self.args, cwd=self.cwd, env=self.env, stdout=subprocess.PIPE,
                                  stderr=subprocess.STDOUT, text=True)
        found: list[str] = []
        ready = threading.Event()

        def drain(p=self.p):  # keep reading: a full pipe would block the child process
            for line in p.stdout:
                self.lines.append(line)
                if wait_for and not ready.is_set():
                    m = re.search(wait_for, line)
                    if m:
                        found.append(m.group(1))
                        ready.set()
            ready.set()

        threading.Thread(target=drain, daemon=True).start()
        if wait_for is None:
            return None
        ready.wait(timeout)
        return found[0] if found else None

    def kill(self) -> None:
        if self.p and self.p.poll() is None:
            self.p.send_signal(signal.SIGKILL)
            self.p.wait(5)

    def stop(self) -> None:
        if self.p and self.p.poll() is None:
            self.p.terminate()
            try:
                self.p.wait(5)
            except subprocess.TimeoutExpired:
                self.kill()


class Sim:
    def __init__(self, dev: str, port: int, sim_bin: str, tmp: Path):
        self.dev, self.port = dev, port
        self.proc = Proc(dev, [sim_bin, "--port", str(port), "--data", str(tmp / dev), "--device-id", dev])
        self.http = httpx.AsyncClient(base_url=f"http://127.0.0.1:{port}/api/v1/", timeout=5)
        self.session = ""
        self.token = ""

    async def call(self, method: str, path: str, body=None, auth: str | None = None):
        h = {"Authorization": "Bearer " + (auth or self.session)} if (auth or self.session) else {}
        r = await self.http.request(method, path, json=body, headers=h)
        return r.status_code, (r.json() if r.content else {})

    async def boot(self, first: bool) -> None:
        code = self.proc.start(r"SETUP CODE: (\S+)" if first else r"(UI:)")
        wait_port(self.port)
        if first:
            st, r = await self.call("POST", "auth/setup", {"code": code, "password": SIM_PW})
            self.session = r["token"]
        else:
            st, r = await self.call("POST", "auth/login", {"password": SIM_PW})
            self.session = r.get("token", "")


async def main(sim_bin: str) -> int:
    tmp = Path(tempfile.mkdtemp(prefix="gc-server-it-"))
    schemas = {n: json.loads((ROOT / "shared/protocol" / f"{n}.schema.json").read_text())
               for n in ("meta", "state", "zone_state", "sensor_state", "flow_state", "event", "cmd_result")}
    broker_cfg = tmp / "broker.yaml"
    broker_cfg.write_text(f"listeners:\n  default:\n    type: tcp\n    bind: 127.0.0.1:{BROKER_PORT}\n"
                          "plugins:\n  amqtt.plugins.authentication.AnonymousAuthPlugin:\n    allow_anonymous: true\n")
    broker = Proc("broker", [str(ROOT / ".venv-mqtt/bin/amqtt"), "-c", str(broker_cfg)])
    sims = {d: Sim(d, p, sim_bin, tmp) for d, p in SIMS.items()}
    env = dict(os.environ, GC_DATA_DIR=str(tmp / "server"), GC_MQTT_HOST="127.0.0.1", GC_MQTT_PORT=str(BROKER_PORT),
               GC_MQTT_BASE_TOPICS=BASE, GC_HTTP_PORT=str(SERVER_PORT), GC_REST_POLL_S="1", GC_SYNC_PERIOD_S="30",
               PYTHONPATH=str(ROOT / "server/backend"))
    server = Proc("server", [sys.executable, "-u", "-m", "gcserver"], cwd=ROOT / "server/backend", env=env)
    api = httpx.AsyncClient(base_url=f"http://127.0.0.1:{SERVER_PORT}/api/", timeout=15)
    csrf = {"v": ""}

    async def sget(path):
        r = await api.get(path)
        return r.json()

    async def spost(path, body=None):
        r = await api.post(path, json=body if body is not None else {}, headers={"X-CSRF-Token": csrf["v"]})
        return r.status_code, r.json()

    async def device(dev):
        return await sget(f"devices/{dev}")

    seen: list[tuple[str, bytes, bool]] = []

    async def observer():
        while True:
            try:
                async with aiomqtt.Client("127.0.0.1", BROKER_PORT, identifier="gc-it-observer", clean_session=True) as c:
                    await c.subscribe(f"{BASE}/#", qos=1)
                    async for m in c.messages:
                        seen.append((str(m.topic), bytes(m.payload), bool(m.retain)))
            except aiomqtt.MqttError:
                await asyncio.sleep(0.5)

    obs_task = None
    try:
        broker.start()
        check(wait_port(BROKER_PORT), "broker listening")
        obs_task = asyncio.create_task(observer())
        for s in sims.values():
            await s.boot(first=True)
            st, r = await s.call("GET", "config")
            cfg = r["config"]
            cfg["zones"] = [{"id": 1, "name": "Lawn", "description": "", "type": "sprinkler",
                             "output": {"driver": "local", "channel": 1}, "enabled": True, "default_s": 30, "max_s": 600},
                            {"id": 2, "name": "Beds", "description": "", "type": "drip",
                             "output": {"driver": "local", "channel": 2}, "enabled": True, "default_s": 30, "max_s": 600}]
            cfg["mqtt"].update({"enabled": True, "host": "127.0.0.1", "port": BROKER_PORT})
            if s.dev == "gc-simit2":  # the simulated analog module answers with 8 mA on input 1 = 4 bar
                cfg["rs485"].update({"enabled": True, "modules": [{"address": 1, "name": "AI", "type": "analog8"}]})
                cfg["sensors"] = [{"id": 1, "name": "Water", "type": "pressure", "module": 1, "channel": 1, "max_mbar": 16000}]
                cfg["flow"].update({"enabled": True, "input": 2})  # pulses: POST sim/flow
            st, _ = await s.call("PUT", "config", {"expected_revision": r["revision"], "config": cfg})
            check(st == 200, f"{s.dev}: zones + MQTT configured")
            st, r = await s.call("POST", "auth/tokens", {"name": "server"})
            s.token = r.get("token", "")
            check(st == 200 and s.token.startswith("gct_"), f"{s.dev}: API token created on the controller")

        code = server.start(r"SETUP CODE: (\S+)", timeout=20)
        check(code is not None and wait_port(SERVER_PORT), "server started and printed a setup code")
        r = await api.post("setup", json={"code": code, "username": "admin", "password": ADMIN_PW})
        check(r.status_code == 200, "server admin created")
        csrf["v"] = r.json()["csrf"]

        # --- discovery, adoption, identity binding ---------------------------------------------------------
        async def _both():
            ids = await _ids(sget)
            return ids if ids and set(SIMS) <= set(ids) else None

        # Wait for both: returning on the first one made the check race the second simulator's meta.
        found = await until(_both, 10) or await _ids(sget)
        check(found and set(SIMS) <= set(found), f"both simulators discovered over MQTT: {found}")
        st, r = await spost("devices/gc-simit1/adopt", {"name": "Sim 1", "rest_url": "http://127.0.0.1:18102",
                                                        "api_token": sims["gc-simit2"].token})
        check(st == 409 and r.get("error") == "device_id_mismatch", "token/URL of another controller rejected")
        for d, s in sims.items():
            st, r = await spost(f"devices/{d}/adopt", {"name": d, "rest_url": f"http://127.0.0.1:{s.port}",
                                                       "api_token": s.token})
            check(st == 200 and r["device"]["proto"] == 1, f"{d} adopted (proto 1)")
        ok = await until(lambda: _all_online(device, list(SIMS)), 15)
        if not check(bool(ok), "both controllers online (MQTT + REST)"):
            for d in SIMS:
                print("       ", d, (await device(d))["link"])
        d1 = await device("gc-simit1")
        stc, c1 = await sims["gc-simit1"].call("GET", "config")
        rev0 = c1["revision"]
        check(d1["config"]["reported_revision"] == rev0 and len(d1["zones"]) == 2,
              f"reported config synced (revision {rev0}, 2 zones)")

        # --- sensors (ADR-055): read over REST although MQTT is up --------------------------------------------
        async def _pressure():
            d = await device("gc-simit2")
            return d if [(x["state"], x["mbar"]) for x in d["sensors"]] == [("ok", 4000)] else None

        d2 = await until(_pressure, 10)
        check(bool(d2) and d2["link"]["mqtt"] == "up", "pressure of gc-simit2 read by the server with MQTT up")
        check((await device("gc-simit1"))["sensors"] == [], "controller without sensors shows none")

        await sims["gc-simit2"].call("POST", "sim/flow", {"hz": 76})
        # --- a soil probe added in the server's editor (ADR-057): token, module list protected -------------------------
        rep = (await sget("devices/gc-simit2/config"))["reported"]
        probe = {"id": 2, "name": "Beds soil", "type": "soil_moisture", "module": 1, "channel": 2, "value_4ma": 0, "value_20ma": 100,
                 "offset": 0, "unit": "% VWC", "alarm_low": 30, "alarm_hysteresis": 5, "zones": [1]}

        async def _draft(cfg):
            r = await api.put("devices/gc-simit2/config/draft", json={"base_revision": rep["revision"], "config": cfg}, headers={"X-CSRF-Token": csrf["v"]})
            return r.status_code, r.json()

        st, r = await _draft({**rep["config"], "sensors": rep["config"]["sensors"] + [{**probe, "channel": 1}]})
        check(st == 422 and r["fields"] == [{"path": "sensors[1].channel", "code": "duplicate"}], "two sensors on one input refused when the draft is saved")
        await sims["gc-simit2"].call("POST", "sim/rs485", {"channel": 2, "value": 12000})
        st, r = await _draft({**rep["config"], "sensors": rep["config"]["sensors"] + [probe]})
        check(st == 200, f"draft with a soil probe saved: {r}")
        st, r = await spost("devices/gc-simit2/config/draft/apply", {})
        check(st == 200, f"draft applied with the API token: {r}")

        async def _soil(want):
            x = [x for x in (await device("gc-simit2"))["sensors"] if x["id"] == 2]
            return x[0] if x and (x[0]["value"], x[0]["alarm"]) == want else None

        x = await until(lambda: _soil((50, None)), 15)
        check(bool(x) and x["unit"] == "% VWC" and x["zones"] == [{"id": 1, "name": "Lawn"}], f"soil probe on the server: {x}")
        await sims["gc-simit2"].call("POST", "sim/rs485", {"channel": 2, "value": 7200})
        check(bool(await until(lambda: _soil((20, "low")), 15)), "too dry: low alarm on the server")
        al = [(a["code"], a["detail"]) for a in (await sget("alarms"))["alarms"] if a["code"] == "sensor_low"]
        check(al == [("sensor_low", "#2 Beds soil")], f"the alarm names the sensor: {al}")
        h = await sget("devices/gc-simit2/sensors/2/history")
        pts = h["points"]  # 5 min steps: 50 and 20 may fall into two of them
        check(h["unit"] == "% VWC" and bool(pts) and min(x[2] for x in pts) >= 20 and max(x[3] for x in pts) == 50, f"history of the probe: {pts[-2:]}")
        await sims["gc-simit2"].call("POST", "sim/rs485", {"channel": 2, "value": 12000})

        # --- commands -----------------------------------------------------------------------------------------
        st, r = await spost("devices/gc-simit1/commands", {"command": "zone_start", "object_id": 1, "duration_s": 30})
        check(r["status"] == "rejected" and r["result"] in ("disarmed", "rejected_reconnect_window"),
              f"start refused while disarmed (controller decides: {r['result']})")
        st, r = await spost("devices/gc-simit1/commands", {"command": "arm", "mode": "manual"})
        check(r["status"] == "ok" and r["channel"] == "rest", "arm via REST (MQTT arming disabled on the controller)")
        await asyncio.sleep(3.2)  # controller ignores starts in the 3 s window after (re)subscribe - be safe
        st, r = await spost("devices/gc-simit1/commands", {"command": "zone_start", "object_id": 1, "duration_s": 30})
        check(r["status"] == "ok" and r["channel"] == "mqtt", f"zone start via MQTT acknowledged ({r['status']}/{r['result']})")
        stc, s1 = await sims["gc-simit1"].call("GET", "status")
        check(s1["current"] and s1["current"]["zone_id"] == 1, "simulator waters zone 1")
        st, r = await spost("devices/gc-simit1/commands", {"command": "zone_start", "object_id": 1, "duration_s": 30})
        check(r["status"] == "rejected" and r["result"] == "already_active", "repeated start does not extend watering")
        t0 = time.time()
        st, r = await spost("devices/gc-simit1/commands", {"command": "stop"})
        check(r["status"] == "ok" and "mqtt" in r["channel"] and "rest" in r["channel"],
              f"STOP over both channels in {time.time() - t0:.2f} s")
        stc, s1 = await sims["gc-simit1"].call("GET", "status")
        check(s1["current"] is None and s1["mode"] == "disarmed", "STOP stopped and disarmed the controller")

        # --- protocol conformance (real messages vs shared/protocol schemas) ---------------------------------
        await asyncio.sleep(1.5)
        sf = (await sims["gc-simit2"].call("GET", "status"))[1]["flow"]
        check(sf["state"] == "flowing" and 9 < sf["lpm"] < 11 and sf["total_l"] > 0, f"flow meter of gc-simit2, kept by the server's draft: {sf}")
        kinds = ("meta", "state", "event", "cmd_result", "sensor_state", "flow_state")
        counted = {k: 0 for k in kinds}
        bad = []
        for topic, payload, _retain in list(seen):
            parts = topic.split("/")
            if len(parts) < 3:
                continue
            kind = parts[2] if len(parts) == 3 else (f"{parts[2]}_state" if parts[2] in ("zone", "sensor", "flow") and parts[-1] == "state" else None)
            if kind in schemas:
                try:
                    jsonschema.validate(json.loads(payload), schemas[kind])
                    counted[kind] = counted.get(kind, 0) + 1
                except Exception as e:  # noqa: BLE001
                    bad.append(f"{topic}: {str(e)[:80]}")
        check(not bad and all(counted.get(k, 0) > 0 for k in kinds), f"MQTT messages match schemas {counted} {bad[:2]}")
        async with aiomqtt.Client("127.0.0.1", BROKER_PORT, identifier="gc-it-late", clean_session=True) as late:
            await late.subscribe(f"{BASE}/+/cmd/#", qos=1)
            got = []
            try:
                async with asyncio.timeout(1.0):
                    async for m in late.messages:
                        if "/cmd/" in str(m.topic):  # amqtt 0.12 over-matches '+/cmd/#'; filter here
                            got.append(str(m.topic))
            except TimeoutError:
                pass
        check(not got, f"no retained command left on the broker {got[:3]}")

        # --- configuration sync and conflict ------------------------------------------------------------------
        cfg = (await sget("devices/gc-simit1/config"))["reported"]["config"]
        cfg["zones"][0]["name"] = "Front lawn"
        r = await api.put("devices/gc-simit1/config/draft", json={"base_revision": rev0, "config": cfg},
                          headers={"X-CSRF-Token": csrf["v"]})
        st, r = await spost("devices/gc-simit1/config/draft/apply")
        stc, c1 = await sims["gc-simit1"].call("GET", "config")
        check(st == 200 and c1["config"]["zones"][0]["name"] == "Front lawn" and c1["revision"] == rev0 + 1,
              "server draft applied to the controller (revision +1)")
        cfg["zones"][1]["name"] = "Server name"
        await api.put("devices/gc-simit1/config/draft", json={"base_revision": rev0 + 1, "config": cfg},
                      headers={"X-CSRF-Token": csrf["v"]})
        local = c1["config"]
        local["zones"][1]["name"] = "Local name"
        st, _ = await sims["gc-simit1"].call("PUT", "config", {"expected_revision": rev0 + 1, "config": local})
        st, r = await spost("devices/gc-simit1/config/draft/apply")
        stc, c1 = await sims["gc-simit1"].call("GET", "config")
        check(st == 409 and r.get("error") == "revision_conflict" and c1["config"]["zones"][1]["name"] == "Local name",
              "concurrent local edit: conflict reported, controller config not overwritten")
        conf = await sget("devices/gc-simit1/config")
        check(bool(conf["draft"]) and conf["draft"]["status"] == "conflict" and conf["reported"]["revision"] == rev0 + 2,
              "server shows conflict and the new revision")
        await spost("devices/gc-simit1/config/draft/rebase")
        st, r = await spost("devices/gc-simit1/config/draft/apply")
        check(st == 200, "after explicit rebase the draft applies")

        # --- history ------------------------------------------------------------------------------------------
        ev = await until(lambda: _events(sget, "gc-simit1", "zone_stopped"), 10)
        check(bool(ev), "zone_stopped event archived on the server")
        runs = (await sget("runs?device_id=gc-simit1"))["runs"]
        check(runs and runs[0]["zone_id"] == 1 and runs[0]["reason"] == "stop_all", "watering run reconstructed")

        # --- failure: broker down -> REST fallback; controller autonomy ------------------------------------------
        await sims["gc-simit2"].call("POST", "arm", {"mode": "manual"})
        await sims["gc-simit2"].call("POST", "zones/2/start", {"request_id": "it-auto-1", "duration_s": 6})
        t_start = time.time()
        broker.kill()
        check(True, "broker killed while gc-simit2 waters zone 2 for 6 s")
        deg = await until(lambda: _link_is(device, "gc-simit2", ("degraded",)), 12)
        check(bool(deg), "server: controller degraded (MQTT down, REST up)")
        stopped = await until(lambda: _sim_idle(sims["gc-simit2"]), 12)
        check(bool(stopped) and 5.0 <= time.time() - t_start <= 9.0,
              f"controller stopped on its own deadline without broker ({time.time() - t_start:.1f} s)")
        st, r = await spost("devices/gc-simit1/commands", {"command": "arm", "mode": "manual"})
        st, r = await spost("devices/gc-simit1/commands", {"command": "zone_start", "object_id": 2, "duration_s": 3})
        check(r["status"] == "ok" and r["channel"] == "rest", "with the broker down commands go over REST")
        await asyncio.sleep(1)
        await spost("devices/gc-simit1/commands", {"command": "stop"})

        # --- broker back ---------------------------------------------------------------------------------------
        broker.start()
        wait_port(BROKER_PORT)
        on = await until(lambda: _all_online(device, list(SIMS)), 40, 0.5)
        check(bool(on), "after broker restart both controllers are online again")
        ev = await until(lambda: _events(sget, "gc-simit2", "zone_stopped"), 10)
        check(bool(ev), "events from the broker outage were backfilled over REST")
        hist = await sget("devices/gc-simit2/sensors/1/history")
        zones = {z["zone_id"]: (z["name"], z["avg"]) for z in hist["zones"]}
        check(zones == {0: ("", 4000), 2: ("Beds", 4000)} and [b["name"] for b in hist["watering"]] == ["Beds"],
              f"pressure recorded while idle and while zone 2 watered: {zones}")

        # --- failure: server down while watering ---------------------------------------------------------------
        await sims["gc-simit2"].call("POST", "arm", {"mode": "manual"})
        await sims["gc-simit2"].call("POST", "zones/1/start", {"request_id": "it-auto-2", "duration_s": 5})
        t_start = time.time()
        server.kill()
        stopped = await until(lambda: _sim_idle(sims["gc-simit2"]), 12)
        check(bool(stopped) and time.time() - t_start <= 8.0,
              f"controller finished watering without the server ({time.time() - t_start:.1f} s)")
        server.start(r"(Uvicorn running|Application startup complete)", timeout=20)
        check(wait_port(SERVER_PORT), "server restarted (state in SQLite)")
        r = await api.post("auth/login", json={"username": "admin", "password": ADMIN_PW})
        csrf["v"] = r.json()["csrf"]
        on = await until(lambda: _all_online(device, list(SIMS)), 20)
        check(bool(on), "after server restart both controllers online")
        ev = await until(lambda: _run_count(sget, "gc-simit2", 2), 15)
        check(bool(ev), "watering done while the server was down appears in its history")

        # --- failure: controller restart and controller crash ---------------------------------------------------
        before = (await device("gc-simit1"))["boot_id"]
        await sims["gc-simit1"].call("POST", "sim/reboot", {})
        changed = await until(lambda: _boot_changed(device, "gc-simit1", before), 10)
        check(bool(changed), "controller restart detected (new boot_id)")
        notes = (await sget("notifications"))["notifications"]
        check(any(n["code"] == "device_restarted" and n["device_id"] == "gc-simit1" for n in notes), "restart notified")
        stc, s1 = await sims["gc-simit1"].call("GET", "status")
        check(s1["mode"] == "disarmed", "controller is disarmed after restart (ADR-013)")
        sims["gc-simit2"].proc.kill()
        off = await until(lambda: _link_is(device, "gc-simit2", ("offline",)), 30)
        check(bool(off), "crashed controller: offline (LWT + REST)")
        al = await until(lambda: _has_alarm(sget, "gc-simit2", "device_offline"), 6)
        check(bool(al), "device_offline alarm raised")
        st, r = await spost("devices/gc-simit2/commands", {"command": "zone_start", "object_id": 1})
        check(r["status"] == "failed" and r["result"] == "device_offline", "start to an offline controller refused immediately")
        await sims["gc-simit2"].boot(first=False)
        on = await until(lambda: _link_is(device, "gc-simit2", ("online",)), 40, 0.5)
        check(bool(on), "controller back online after restart")
    finally:
        if obs_task:
            obs_task.cancel()
        for s in sims.values():
            s.proc.stop()
        server.stop()
        broker.stop()
        if failures:
            print("\nserver log tail:\n" + "".join(server.lines[-20:]))
        shutil.rmtree(tmp, ignore_errors=True)
    print("\nRESULT:", "PASS" if not failures else f"FAIL ({len(failures)})")
    return 0 if not failures else 1


async def _ids(sget):
    try:
        return [d["device_id"] for d in (await sget("devices"))["devices"]]
    except Exception:  # noqa: BLE001
        return None


async def _all_online(device, devs):
    try:
        for d in devs:
            if (await device(d))["link"]["status"] != "online":
                return False
        return True
    except Exception:  # noqa: BLE001
        return False


async def _link_is(device, dev, states):
    try:
        return (await device(dev))["link"]["status"] in states
    except Exception:  # noqa: BLE001
        return False


async def _has_alarm(sget, dev, code):
    try:
        return any(a["code"] == code and a["device_id"] == dev and a["active"] for a in (await sget("alarms"))["alarms"])
    except Exception:  # noqa: BLE001
        return False


async def _sim_idle(sim):
    try:
        st, s = await sim.call("GET", "status")
        return st == 200 and s["current"] is None
    except Exception:  # noqa: BLE001
        return False


async def _events(sget, dev, typ):
    try:
        return (await sget(f"events?device_id={dev}&type={typ}"))["events"]
    except Exception:  # noqa: BLE001
        return None


async def _run_count(sget, dev, n):
    try:
        return len((await sget(f"runs?device_id={dev}"))["runs"]) >= n
    except Exception:  # noqa: BLE001
        return False


async def _boot_changed(device, dev, before):
    try:
        b = (await device(dev))["boot_id"]
        return b and b != before
    except Exception:  # noqa: BLE001
        return False


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--sim", required=True)
    a = ap.parse_args()
    sys.exit(asyncio.run(main(os.path.abspath(a.sim))))
