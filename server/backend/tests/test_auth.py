from conftest import ADMIN_PW, Client


def test_setup_flow(app_env):
    app, c = app_env
    assert c.get("/api/setup").json() == {"needed": True, "active": True}
    assert c.get("/api/devices").status_code == 401
    code = app.state.ctx.setup.code
    assert c.post("/api/setup", json={"code": "AAAAA-AAAAA", "username": "admin", "password": ADMIN_PW}).status_code == 401
    assert c.post("/api/setup", json={"code": code, "username": "admin", "password": "short"}).status_code == 422
    r = c.post("/api/setup", json={"code": code, "username": "admin", "password": ADMIN_PW})
    assert r.status_code == 200
    assert "gc_session" in r.cookies or c.tc.cookies.get("gc_session")
    assert r.json()["user"]["role"] == "admin"
    # One-time: further attempts are refused.
    assert c.post("/api/setup", json={"code": code, "username": "x", "password": ADMIN_PW}).status_code == 403
    assert c.get("/api/setup").json()["needed"] is False
    # Password is not stored in clear text.
    row = app.state.ctx.db.one("SELECT pw_hash FROM users WHERE username='admin'")
    assert ADMIN_PW not in row["pw_hash"] and row["pw_hash"].startswith("scrypt$")


def test_setup_code_attempts_limited(app_env):
    app, c = app_env
    code = app.state.ctx.setup.code
    for _ in range(5):
        c.post("/api/setup", json={"code": "WRONG-WRONG", "username": "admin", "password": ADMIN_PW})
    assert c.post("/api/setup", json={"code": code, "username": "admin", "password": ADMIN_PW}).status_code == 403


def test_csrf_and_origin(admin):
    app, c = admin
    good = c.csrf
    c.csrf = ""
    r = c.post("/api/devices/gc-fake01/sync")
    assert r.status_code == 403 and r.json()["error"] == "csrf"
    c.csrf = good
    r = c.post("/api/users", json={"username": "op", "password": "operator-pass-1", "role": "operator"},
               headers={"Origin": "http://evil.example"})
    assert r.status_code == 403 and r.json()["error"] == "forbidden_origin"
    r = c.post("/api/users", json={"username": "op", "password": "operator-pass-1", "role": "operator"},
               headers={"Origin": "http://testserver"})
    assert r.status_code == 200


def test_login_logout_throttle(admin):
    app, c = admin
    assert c.post("/api/auth/logout").status_code == 200
    assert c.get("/api/auth/me").status_code == 401
    for _ in range(5):
        assert c.post("/api/auth/login", json={"username": "admin", "password": "wrong-password"}).status_code == 401
    r = c.post("/api/auth/login", json={"username": "admin", "password": "wrong-password"})
    assert r.status_code in (401, 429)
    r = c.post("/api/auth/login", json={"username": "admin", "password": ADMIN_PW})
    assert r.status_code == 429 and r.json()["retry_after"] >= 1


def test_roles(admin):
    app, c = admin
    for name, role in (("viewer1", "viewer"), ("oper1", "operator")):
        assert c.post("/api/users", json={"username": name, "password": "long-password-1", "role": role}).status_code == 200
    from fastapi.testclient import TestClient
    with TestClient(app, base_url="http://testserver") as tc2:
        v = Client(tc2)
        r = v.post("/api/auth/login", json={"username": "viewer1", "password": "long-password-1"})
        v.csrf = r.json()["csrf"]
        assert v.get("/api/devices").status_code == 200
        assert v.post("/api/devices/gc-fake01/commands", json={"command": "stop"}).status_code == 403
        assert v.get("/api/users").status_code == 403
        assert v.get("/api/audit").status_code == 403
        v.post("/api/auth/logout")
        r = v.post("/api/auth/login", json={"username": "oper1", "password": "long-password-1"})
        v.csrf = r.json()["csrf"]
        # operator may control, but not configure
        assert v.post("/api/devices/gc-fake01/commands", json={"command": "stop"}).status_code == 404  # unknown device
        assert v.put("/api/devices/gc-fake01/config/draft", json={"base_revision": 0, "config": {}}).status_code == 403


def test_last_admin_protected_and_password_change(admin):
    app, c = admin
    me = c.get("/api/auth/me").json()["user"]
    assert c.patch(f"/api/users/{me['id']}", json={"role": "viewer"}).status_code == 409
    assert c.delete(f"/api/users/{me['id']}").status_code == 409
    r = c.post("/api/auth/password", json={"current": ADMIN_PW, "new": "new-admin-password"})
    assert r.status_code == 200
    c.csrf = r.json()["csrf"]
    assert c.get("/api/auth/me").status_code == 200


def test_security_headers(admin):
    app, c = admin
    r = c.get("/api/health")
    assert "default-src 'self'" in r.headers["content-security-policy"]
    assert r.headers["x-frame-options"] == "DENY"
    assert r.headers["cache-control"] == "no-store"


def test_allowed_hosts(tmp_path):
    from fastapi.testclient import TestClient
    from gcserver.app import create_app
    from gcserver.settings import Settings
    s = Settings()
    s.data_dir = tmp_path / "d"
    s.allowed_hosts = ["garden.example.lan"]
    app = create_app(s, background=False)
    with TestClient(app, base_url="http://garden.example.lan") as tc:
        assert tc.get("/api/health").status_code == 200
        assert tc.get("/api/health", headers={"Host": "evil.example"}).status_code == 400
        assert tc.get("/api/health", headers={"Host": "127.0.0.1:8088"}).status_code == 200
