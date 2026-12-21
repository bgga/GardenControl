import sys
from pathlib import Path

import pytest
from fastapi.testclient import TestClient

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
sys.path.insert(0, str(Path(__file__).resolve().parent))

from fake_device import TOKEN, FakeDevice  # noqa: E402
from gcserver.app import create_app  # noqa: E402
from gcserver.settings import Settings  # noqa: E402

ADMIN_PW = "admin-password-123"
HOST = "testserver"


class Client:
    """TestClient wrapper that sends the CSRF header on mutations."""

    def __init__(self, tc: TestClient):
        self.tc = tc
        self.csrf = ""

    def _h(self, extra=None):
        h = {"X-CSRF-Token": self.csrf} if self.csrf else {}
        h.update(extra or {})
        return h

    def get(self, url, **kw):
        return self.tc.get(url, **kw)

    def post(self, url, json=None, headers=None, **kw):
        return self.tc.post(url, json=json if json is not None else ({} if "content" not in kw else None),
                            headers=self._h(headers), **kw)

    def put(self, url, json=None, headers=None, **kw):
        return self.tc.put(url, json=json, headers=self._h(headers), **kw)

    def patch(self, url, json=None, headers=None):
        return self.tc.patch(url, json=json, headers=self._h(headers))

    def delete(self, url, headers=None):
        return self.tc.delete(url, headers=self._h(headers))


@pytest.fixture
def device():
    return FakeDevice()


@pytest.fixture
def app_env(tmp_path, device):
    s = Settings()
    s.data_dir = tmp_path / "data"
    s.rest_poll_s = 0.2
    s.sync_period_s = 3600
    s.rest_offline_s = 0.5
    s.command_timeout_s = 1.0
    app = create_app(s, rest_transport=device.transport())
    with TestClient(app, base_url=f"http://{HOST}") as tc:
        yield app, Client(tc)


@pytest.fixture
def admin(app_env):
    app, c = app_env
    code = app.state.ctx.setup.code
    r = c.post("/api/setup", json={"code": code, "username": "admin", "password": ADMIN_PW})
    assert r.status_code == 200, r.text
    c.csrf = r.json()["csrf"]
    return app, c


def adopt(c: Client, device_id="gc-fake01", token=TOKEN):
    return c.post(f"/api/devices/{device_id}/adopt",
                  json={"name": "Fake", "rest_url": "http://gc-fake01.lan", "api_token": token})


def wait_for(pred, timeout=5.0):
    import time
    end = time.time() + timeout
    while time.time() < end:
        if pred():
            return True
        time.sleep(0.05)
    return False
