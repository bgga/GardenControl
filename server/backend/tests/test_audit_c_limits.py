"""Regression tests for the audit of server 0.6.0-rc.2 (docs/AUDIT_0.6.0-rc.6.md), stage 1: request size limit, secrets
in the log and older firmware. Every test failed before its fix."""
import logging

import httpx
import pytest
from conftest import adopt, wait_for
from gcserver import firmware
from gcserver.app import configure_logging

DEV = "gc-fake01"


# ---- S-3: request size limit ----------------------------------------------------------------------------------

@pytest.mark.parametrize("method,path", [
    ("POST", "/api/firmware/import"), ("POST", "/api/firmware/x"), ("DELETE", "/api/firmware/1"),
    ("POST", "/api/map/image"), ("POST", "/api/backups/restore/x")])
def test_only_the_upload_routes_accept_large_bodies(app_env, method, path):
    _, c = app_env
    sent = []

    def chunks():
        for _ in range(64):
            sent.append(1)
            yield b" " * 65536

    r = c.tc.request(method, path, content=chunks(), headers={"Content-Type": "application/json"})
    assert r.status_code == 413, r.text


# ---- S-6: secrets in the log ------------------------------------------------------------------------------------

def test_request_urls_are_not_logged(caplog):
    configure_logging("info")
    with caplog.at_level(logging.INFO):  # root level, as basicConfig sets it in production (pytest owns the handlers)
        with httpx.Client(transport=httpx.MockTransport(lambda r: httpx.Response(200))) as h:
            h.post("https://ha.lan/api/webhook/SECRET-ID?token=SECRET-TOKEN")
    assert "SECRET" not in caplog.text


# ---- S-7: older firmware needs a separate confirmation -------------------------------------------------------------

def test_older_firmware_needs_a_separate_confirmation(admin, device):
    app, c = admin
    db = app.state.ctx.db
    device.fw_version = "0.6.0-rc.5"
    device.caps.append("ota_v1")
    assert adopt(c).status_code == 200
    assert wait_for(lambda: app.state.ctx.manager.device_row(DEV)["fw_version"] == "0.6.0-rc.5")
    assert firmware.is_older("0.5.0", "0.6.0-rc.5") and firmware.is_older("0.6.0-rc.4", "0.6.0-rc.5")
    assert not firmware.is_older("0.6.0", "0.6.0-rc.5") and not firmware.is_older("0.5.0", "custom-build")
    db.x("INSERT INTO firmware_images(version,sha256,size,filename,notes,uploaded_at,uploaded_by,source,release_tag,"
         "verified,kind) VALUES('0.5.0',?,10,'x.bin','',0,NULL,'github','v0.5.0',1,'controller')", ("0" * 64,))
    img = db.one("SELECT id FROM firmware_images")["id"]
    r = c.post(f"/api/devices/{DEV}/firmware", json={"image_id": img})
    assert r.status_code == 409 and r.json()["error"] == "downgrade_not_confirmed"
    assert r.json()["from_version"] == "0.6.0-rc.5" and DEV not in app.state.ctx.manager.fw_jobs
    r = c.post(f"/api/devices/{DEV}/firmware", json={"image_id": img, "allow_downgrade": True})
    assert r.json().get("error") != "downgrade_not_confirmed"
