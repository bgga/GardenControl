"""SPA/static file serving: only files inside the UI directory, SPA fallback, cache headers (CodeQL py/path-injection)."""
import sys
from pathlib import Path

import pytest
from fastapi.testclient import TestClient

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from gcserver.app import create_app  # noqa: E402
from gcserver.settings import Settings  # noqa: E402


@pytest.fixture
def client(tmp_path):
    static = tmp_path / "static"
    (static / "assets").mkdir(parents=True)
    (static / "index.html").write_text("INDEX")
    (static / "assets" / "app-abc.js").write_text("JS")
    (static / "sw.js").write_text("SW")
    (tmp_path / "secret.txt").write_text("SECRET")
    (static / "link.txt").symlink_to(tmp_path / "secret.txt")
    s = Settings()
    s.data_dir = tmp_path / "data"
    s.static_dir = static
    with TestClient(create_app(s), base_url="http://testserver") as tc:
        yield tc


def test_serves_files_with_cache_headers(client):
    r = client.get("/")
    assert r.text == "INDEX" and r.headers["cache-control"] == "no-cache"
    r = client.get("/assets/app-abc.js")
    assert r.text == "JS" and "immutable" in r.headers["cache-control"]
    r = client.get("/sw.js")
    assert r.text == "SW" and r.headers["cache-control"] == "no-cache"


def test_spa_routes_fall_back_to_index(client):
    r = client.get("/devices/gc-sim01")
    assert r.status_code == 200 and r.text == "INDEX"
    assert client.get("/api/does-not-exist").status_code == 404


@pytest.mark.parametrize("path", [
    "/..%2fsecret.txt",
    "/assets/..%2f..%2fsecret.txt",
    "/%2E%2E%2Fsecret.txt",
    "/%2Fetc%2Fpasswd",
    "/link.txt",          # symlink pointing outside the UI directory
    "/a%00b",             # NUL byte must not raise
    "/assets",            # directory, not a file
])
def test_never_serves_outside_the_ui_directory(client, path):
    r = client.get(path)
    if path.startswith("/assets/"):  # a missing script is an error, not the page (audit S-9)
        assert r.status_code == 404 and r.json() == {"error": "not_found"}
    else:
        assert r.status_code == 200 and r.text == "INDEX"
