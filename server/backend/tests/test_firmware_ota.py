"""Firmware distribution (ADR-034): GitHub release import with SHA256SUMS check, verified-only sending, controller
preconditions and the background upload job."""
import hashlib
import struct

import httpx
import pytest
from fastapi.testclient import TestClient

from conftest import ADMIN_PW, HOST, Client, adopt, wait_for
from gcserver import firmware
from gcserver.app import create_app
from gcserver.settings import Settings

TAG = "v9.9.9"
RELEASES_URL = "https://api.github.com/repos/bgga/GardenControl/releases?per_page=50"


def gh_release(tag, prerelease=False, draft=False, assets=None, published="2026-12-14T14:40:46Z"):
    v = tag[1:] if tag.startswith("v") else tag
    names = assets if assets is not None else [f"gardencontrol-controller-{v}.bin", f"gardencontrol-firmware-{v}.zip",
                                               "SHA256SUMS"]
    return {"tag_name": tag, "name": f"GardenControl {v}", "draft": draft, "prerelease": prerelease,
            "published_at": published, "body": "text from GitHub", "assets": [{"name": n, "size": 1} for n in names]}


# Like the GitHub API (newest first), with everything the list must leave out.
RELEASES = [
    gh_release("server-v0.5.0", assets=["gardencontrol-server-0.5.0.tar.gz", "SHA256SUMS"]),
    gh_release(TAG),
    gh_release("v0.4.3", prerelease=True),
    gh_release("v0.4.1"),
    gh_release("v0.4.0"),
    gh_release("v0.4.0-rc.1", prerelease=True),
    gh_release("v0.4.2", prerelease=True, assets=["gardencontrol-firmware-0.4.2.zip", "SHA256SUMS"]),  # no image
    gh_release("v0.4.4", draft=True),
    gh_release("v0.4.5-dev", prerelease=True),
    gh_release("v0.3.0-rc.1", prerelease=True),  # before OTA (0.4.0)
    gh_release("v0.2.0"),
    {"tag_name": ["v1.0.0"], "assets": "x"},
    "garbage",
]


def controller_image(version=b"9.9.9", marker=b"GC-IMAGE-KIND:" + b"controller;", size=4096) -> bytes:
    hdr = bytearray(32)
    hdr[0] = 0xE9
    hdr[12] = 9
    desc = bytearray(256)
    struct.pack_into("<I", desc, 0, 0xABCD5432)
    desc[16:16 + len(version)] = version
    desc[48:48 + 13] = b"gardencontrol"
    body = bytearray(size)
    body[100:100 + len(marker)] = marker
    return bytes(hdr + desc + body)


class FakeGitHub:
    def __init__(self, image: bytes, listed_sha: str | None = None):
        self.image = image
        self.sha = listed_sha or hashlib.sha256(image).hexdigest()
        self.urls: list[str] = []
        self.api = lambda: httpx.Response(200, json=RELEASES)  # a fresh response per request

    def handle(self, req: httpx.Request) -> httpx.Response:
        url = str(req.url)
        self.urls.append(url)
        if url == RELEASES_URL:
            return self.api()
        base = f"https://github.com/bgga/GardenControl/releases/download/{TAG}/"
        if url == base + "SHA256SUMS":
            return httpx.Response(200, text=f"{'0' * 64}  gardencontrol-firmware-9.9.9.zip\n"
                                            f"{self.sha}  gardencontrol-controller-9.9.9.bin\n")
        if url == base + "gardencontrol-controller-9.9.9.bin":
            # Like GitHub: the asset is served from another https host after a redirect.
            return httpx.Response(302, headers={"Location": "https://objects.example/asset.bin"})
        if url == "https://objects.example/asset.bin":
            return httpx.Response(200, content=self.image)
        return httpx.Response(404)


@pytest.fixture
def env(tmp_path, device):
    gh = FakeGitHub(controller_image())

    def make(github: FakeGitHub = gh):
        s = Settings()
        s.data_dir = tmp_path / "data"
        s.rest_poll_s = 0.2
        s.sync_period_s = 3600
        s.command_timeout_s = 1.0
        return create_app(s, rest_transport=device.transport(), release_transport=httpx.MockTransport(github.handle))

    return make, gh


def login(app, tc) -> Client:
    c = Client(tc)
    r = c.post("/api/setup", json={"code": app.state.ctx.setup.code, "username": "admin", "password": ADMIN_PW})
    assert r.status_code == 200, r.text
    c.csrf = r.json()["csrf"]
    return c


def test_import_verifies_release_checksum_and_marks_verified(env):
    make, gh = env
    app = make()
    with TestClient(app, base_url=f"http://{HOST}") as tc:
        c = login(app, tc)
        assert c.post("/api/firmware/import", json={"tag": "9.9.9"}).json()["error"] == "bad_tag"
        r = c.post("/api/firmware/import", json={"tag": TAG})
        assert r.status_code == 200, r.text
        assert r.json()["verified"] is True and r.json()["kind"] == "controller"
        lst = c.get("/api/firmware").json()
        img = lst["images"][0]
        assert img["verified"] == 1 and img["source"] == "github" and img["release_tag"] == TAG
        assert any(u.startswith("https://github.com/bgga/GardenControl/releases/download/v9.9.9/") for u in gh.urls)


def test_release_tag_is_rebuilt_from_numbers():
    assert firmware.release_version("v0.4.0") == "0.4.0"
    assert firmware.release_version("v0.3.0-rc.1") == "0.3.0-rc.1"
    for bad in ("0.4.0", "v0.4.0\n", "v0.4", "v01.4.0", "v0.4.0-dev", "v0.4.0-rc.1/../x", "v0.4.0?x=1",
                "v\u0663.0.0", "v0.4.0-rc", "", "v0.4.0 "):
        assert firmware.release_version(bad) is None, bad


def test_import_refuses_mismatch_and_commissioning(tmp_path, device):
    for github, code in ((FakeGitHub(controller_image(), listed_sha="1" * 64), "release_sha256_mismatch"),
                         (FakeGitHub(controller_image(marker=b"GC-IMAGE-KIND:" + b"commissioning;")), "not_ota_image"),
                         (FakeGitHub(controller_image(version=b"1.0.0")), "release_version_mismatch")):
        s = Settings()
        s.data_dir = tmp_path / code
        app = create_app(s, rest_transport=device.transport(), release_transport=httpx.MockTransport(github.handle))
        with TestClient(app, base_url=f"http://{HOST}") as tc:
            c = login(app, tc)
            r = c.post("/api/firmware/import", json={"tag": TAG})
            assert r.status_code == 422 and r.json()["error"] == code, r.text
            assert c.get("/api/firmware").json()["images"] == []


def test_send_only_verified_images_to_an_idle_capable_controller(env, device):
    make, _gh = env
    app = make()
    with TestClient(app, base_url=f"http://{HOST}") as tc:
        c = login(app, tc)
        assert adopt(c).status_code == 200
        # A manual upload is never sent.
        up = c.post("/api/firmware?notes=x", content=controller_image(), headers={"Content-Type": "application/octet-stream"})
        assert up.status_code == 200
        manual_id = c.get("/api/firmware").json()["images"][0]["id"]
        r = c.post("/api/devices/gc-fake01/firmware", json={"image_id": manual_id})
        assert r.status_code == 409 and r.json()["error"] == "image_not_verified"
        # Importing the same bytes from the release upgrades the entry to verified.
        assert c.post("/api/firmware/import", json={"tag": TAG}).status_code == 200
        imgs = c.get("/api/firmware").json()["images"]
        assert len(imgs) == 1 and imgs[0]["verified"] == 1
        # Controller without OTA support (< 0.4.0).
        r = c.post("/api/devices/gc-fake01/firmware", json={"image_id": manual_id})
        assert r.status_code == 409 and r.json()["error"] == "device_no_ota"
        device.caps.append("ota_v1")
        # Armed controller: refused by the server already.
        device.mode = "manual"
        r = c.post("/api/devices/gc-fake01/firmware", json={"image_id": manual_id})
        assert r.status_code == 409 and r.json()["error"] == "device_not_idle"
        device.mode = "disarmed"
        # Token without the firmware permission: the controller refuses, the job reports it.
        r = c.post("/api/devices/gc-fake01/firmware", json={"image_id": manual_id})
        assert r.status_code == 202, r.text
        assert wait_for(lambda: c.get("/api/firmware").json()["jobs"].get("gc-fake01", {}).get("state") == "failed")
        assert c.get("/api/firmware").json()["jobs"]["gc-fake01"]["error"] == "firmware_permission_missing"
        # With the permission the image arrives with its SHA-256.
        device.firmware_token = True
        r = c.post("/api/devices/gc-fake01/firmware", json={"image_id": manual_id})
        assert r.status_code == 202
        assert wait_for(lambda: c.get("/api/firmware").json()["jobs"]["gc-fake01"]["state"] == "restarting")
        data, sha = device.ota_images[-1]
        assert hashlib.sha256(data).hexdigest() == sha == imgs[0]["sha256"]
        actions = [a["action"] for a in c.get("/api/audit").json()["audit"]]
        assert "firmware_sent" in actions and "firmware_send_failed" in actions and "firmware_import" in actions


def test_send_requires_admin(env, device):
    make, _gh = env
    app = make()
    with TestClient(app, base_url=f"http://{HOST}") as tc:
        c = login(app, tc)
        assert c.post("/api/users", json={"username": "op", "password": "operator-pass-1", "role": "operator"}).status_code == 200
        op = Client(tc)
        tc.cookies.clear()
        r = op.post("/api/auth/login", json={"username": "op", "password": "operator-pass-1"})
        assert r.status_code == 200, r.text
        op.csrf = r.json()["csrf"]
        assert op.post("/api/devices/gc-fake01/firmware", json={"image_id": 1}).status_code == 403
        assert op.post("/api/firmware/import", json={"tag": TAG}).status_code == 403


def test_unexpected_error_does_not_leave_a_stuck_job(env, device, monkeypatch):
    make, _gh = env
    app = make()
    with TestClient(app, base_url=f"http://{HOST}") as tc:
        c = login(app, tc)
        assert adopt(c).status_code == 200
        assert c.post("/api/firmware/import", json={"tag": TAG}).status_code == 200
        image_id = c.get("/api/firmware").json()["images"][0]["id"]
        device.caps.append("ota_v1")
        device.firmware_token = True

        async def boom(*_a, **_k):
            raise RuntimeError("unexpected")

        from gcserver.rest_client import DeviceRest
        monkeypatch.setattr(DeviceRest, "upload", boom)
        assert c.post("/api/devices/gc-fake01/firmware", json={"image_id": image_id}).status_code == 202
        assert wait_for(lambda: c.get("/api/firmware").json()["jobs"]["gc-fake01"]["state"] == "failed")
        assert c.get("/api/firmware").json()["jobs"]["gc-fake01"]["error"] == "internal_error"
        monkeypatch.undo()
        # The device can be updated again right away.
        assert c.post("/api/devices/gc-fake01/firmware", json={"image_id": image_id}).status_code == 202
        assert wait_for(lambda: c.get("/api/firmware").json()["jobs"]["gc-fake01"]["state"] == "restarting")


def test_version_key_orders_prereleases_first():
    vs = ["0.4.1", "0.4.0", "0.4.0-rc.2", "0.4.0-beta.1", "0.4.0-rc.10", "0.10.0", "0.4.0-alpha.3"]
    assert sorted(vs, key=firmware.version_key) == ["0.4.0-alpha.3", "0.4.0-beta.1", "0.4.0-rc.2", "0.4.0-rc.10",
                                                    "0.4.0", "0.4.1", "0.10.0"]


def test_release_list_offers_importable_firmware_releases(env):
    make, gh = env
    app = make()
    with TestClient(app, base_url=f"http://{HOST}") as tc:
        assert tc.get("/api/firmware/releases").status_code == 401
        c = login(app, tc)
        r = c.get("/api/firmware/releases")
        assert r.status_code == 200, r.text
        body = r.json()
        assert body["repo"] == "bgga/GardenControl" and body["fetched_at"] > 0
        # Firmware only (no server-v*), from 0.4.0 on, with the controller image, no drafts, newest version first.
        assert [x["tag"] for x in body["releases"]] == ["v9.9.9", "v0.4.3", "v0.4.1", "v0.4.0", "v0.4.0-rc.1"]
        assert {x["tag"]: x["prerelease"] for x in body["releases"]}["v0.4.3"] is True
        first = body["releases"][0]
        assert first == {"tag": "v9.9.9", "version": "9.9.9", "prerelease": False, "published_at": 1797259246,
                         "imported": False}
        # No text from GitHub (release names, notes) is passed on.
        assert "text from GitHub" not in r.text and "GardenControl 9.9.9" not in r.text
        # Imported releases are marked; the list itself comes from the cache (one API request so far).
        assert c.post("/api/firmware/import", json={"tag": TAG}).status_code == 200
        lst = c.get("/api/firmware/releases").json()["releases"]
        assert [x["tag"] for x in lst if x["imported"]] == ["v9.9.9"]
        assert gh.urls.count(RELEASES_URL) == 1
        # An explicit refresh within 30 s is still served from the cache; later it asks GitHub again.
        cache = app.state.ctx.release_cache
        clock = [1000.0]
        cache.clock = lambda: clock[0]
        cache.entry = (clock[0], cache.entry[1], cache.entry[2], cache.entry[3])
        clock[0] += 29
        assert c.get("/api/firmware/releases?refresh=1").status_code == 200
        assert gh.urls.count(RELEASES_URL) == 1
        clock[0] += 2
        assert c.get("/api/firmware/releases?refresh=1").status_code == 200
        assert gh.urls.count(RELEASES_URL) == 2
        # Without refresh the list is kept for 10 minutes.
        clock[0] += 599
        c.get("/api/firmware/releases")
        assert gh.urls.count(RELEASES_URL) == 2
        clock[0] += 2
        c.get("/api/firmware/releases")
        assert gh.urls.count(RELEASES_URL) == 3


def test_release_list_requires_admin(env):
    make, gh = env
    app = make()
    with TestClient(app, base_url=f"http://{HOST}") as tc:
        c = login(app, tc)
        assert c.post("/api/users", json={"username": "op", "password": "operator-pass-1", "role": "operator"}).status_code == 200
        op = Client(tc)
        tc.cookies.clear()
        r = op.post("/api/auth/login", json={"username": "op", "password": "operator-pass-1"})
        assert r.status_code == 200, r.text
        assert op.get("/api/firmware/releases").status_code == 403
        assert RELEASES_URL not in gh.urls


@pytest.mark.parametrize("response,code,extra", [
    (lambda: httpx.Response(403, headers={"x-ratelimit-remaining": "0", "x-ratelimit-reset": "1797176446"}),
     "releases_rate_limited", {"reset": 1797176446}),
    (lambda: httpx.Response(429), "releases_rate_limited", {"reset": 0}),
    (lambda: httpx.Response(404), "releases_repo_not_found", {"repo": "bgga/GardenControl"}),
    (lambda: httpx.Response(403), "releases_list_failed", {"status": 403}),
    (lambda: httpx.Response(500), "releases_list_failed", {"status": 500}),
    (lambda: httpx.Response(200, text="not json"), "releases_list_failed", {"detail": "bad_json"}),
    (lambda: httpx.Response(200, json={"message": "x"}), "releases_list_failed", {"detail": "bad_json"}),
    (lambda: httpx.Response(200, content=b"[" + b" " * (firmware.RELEASES_MAX_BYTES + 1) + b"]"),
     "releases_list_failed", {"detail": "too_large"}),
])
def test_release_list_reports_github_errors(env, response, code, extra):
    make, gh = env
    gh.api = response
    app = make()
    with TestClient(app, base_url=f"http://{HOST}") as tc:
        c = login(app, tc)
        r = c.get("/api/firmware/releases")
        assert r.status_code == 502 and r.json() == {"error": code, **extra}, r.text
        # A failure is kept for 30 s, so repeated opening does not hammer the API.
        assert c.get("/api/firmware/releases?refresh=1").status_code == 502
        assert gh.urls.count(RELEASES_URL) == 1


def test_release_list_network_error(env):
    make, gh = env

    def down(req: httpx.Request) -> httpx.Response:
        raise httpx.ConnectError("no route", request=req)

    gh.handle = down  # make() builds the transport from gh.handle
    app = make()
    with TestClient(app, base_url=f"http://{HOST}") as tc:
        c = login(app, tc)
        r = c.get("/api/firmware/releases")
        assert r.status_code == 502 and r.json() == {"error": "releases_list_failed", "detail": "ConnectError"}


def test_delete_image_removes_file_and_entry_but_not_while_it_is_being_sent(env, device):
    make, _gh = env
    app = make()
    with TestClient(app, base_url=f"http://{HOST}") as tc:
        c = login(app, tc)
        assert adopt(c).status_code == 200
        assert c.post("/api/firmware/import", json={"tag": TAG}).status_code == 200
        img = c.get("/api/firmware").json()["images"][0]
        path = app.state.ctx.settings.data_dir / "firmware" / app.state.ctx.db.one(
            "SELECT filename FROM firmware_images WHERE id=?", (img["id"],))["filename"]
        assert path.is_file()
        # An upload of this image is running: the entry stays.
        app.state.ctx.manager.fw_jobs["gc-fake01"] = {"state": "uploading", "version": img["version"],
                                                      "image_id": img["id"]}
        r = c.delete(f"/api/firmware/{img['id']}")
        assert r.status_code == 409 and r.json()["error"] == "image_in_use"
        app.state.ctx.manager.fw_jobs["gc-fake01"]["state"] = "done"
        r = c.delete(f"/api/firmware/{img['id']}")
        assert r.status_code == 200, r.text
        assert not path.exists() and c.get("/api/firmware").json()["images"] == []
        assert c.delete(f"/api/firmware/{img['id']}").status_code == 404
        assert "firmware_deleted" in [a["action"] for a in c.get("/api/audit").json()["audit"]]
        # The release can be imported again.
        assert c.post("/api/firmware/import", json={"tag": TAG}).status_code == 200


def test_upload_job_names_its_image(env, device):
    make, _gh = env
    app = make()
    with TestClient(app, base_url=f"http://{HOST}") as tc:
        c = login(app, tc)
        assert adopt(c).status_code == 200
        assert c.post("/api/firmware/import", json={"tag": TAG}).status_code == 200
        image_id = c.get("/api/firmware").json()["images"][0]["id"]
        device.caps.append("ota_v1")
        device.firmware_token = True
        assert c.post("/api/devices/gc-fake01/firmware", json={"image_id": image_id}).status_code == 202
        assert wait_for(lambda: c.get("/api/firmware").json()["jobs"]["gc-fake01"]["state"] == "restarting")
        assert c.get("/api/firmware").json()["jobs"]["gc-fake01"]["image_id"] == image_id
