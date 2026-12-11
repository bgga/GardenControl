#!/usr/bin/env python3
"""Check the built server UI against the server's CSP (server/backend/gcserver/app.py).

The CSP allows fonts and scripts only from 'self' (data: is allowed for images only). Vite inlines small assets as
data: URIs, which the browser then blocks - unit tests and the dev server (no CSP) do not notice. Usage:

    scripts/ci/check_ui_csp.py [server/frontend/dist]
"""
from __future__ import annotations

import re
import sys
from pathlib import Path

FONT_DATA = re.compile(r"url\(\s*['\"]?data:(?:font/|application/(?:x-)?font|application/octet-stream)", re.I)
SCRIPT_DATA = re.compile(r"data:(?:text|application)/(?:x-)?javascript", re.I)
INLINE_SCRIPT = re.compile(r"<script(?![^>]*\bsrc=)[^>]*>\s*\S", re.I)


def main() -> int:
    dist = Path(sys.argv[1] if len(sys.argv) > 1 else "server/frontend/dist")
    if not (dist / "index.html").is_file():
        print(f"check_ui_csp: {dist}/index.html not found - build the UI first", file=sys.stderr)
        return 2
    problems: list[str] = []
    for f in sorted(dist.rglob("*")):
        if f.suffix not in {".css", ".js", ".html"}:
            continue
        text = f.read_text(encoding="utf-8", errors="replace")
        rel = f.relative_to(dist)
        if FONT_DATA.search(text):
            problems.append(f"{rel}: font inlined as data: URI (CSP font-src 'self' blocks it)")
        if SCRIPT_DATA.search(text):
            problems.append(f"{rel}: script as data: URI (CSP script-src 'self' blocks it)")
        if f.suffix == ".html" and INLINE_SCRIPT.search(text):
            problems.append(f"{rel}: inline <script> (CSP script-src 'self' blocks it)")
    for p in problems:
        print(f"check_ui_csp: {p}", file=sys.stderr)
    if problems:
        return 1
    print(f"check_ui_csp: {dist} OK (no data: fonts/scripts, no inline scripts)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
