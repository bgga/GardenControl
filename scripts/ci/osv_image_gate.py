#!/usr/bin/env python3
"""Gate for container image scans (osv-scanner --format json): fails on High/Critical vulnerabilities
(max CVSS >= 7.0) for which the image's own distribution release already ships a fix; everything else is
reported only (a base-image CVE without a fix cannot be acted on and must not keep CI red).
Usage: osv_image_gate.py <osv-scanner.json> [--threshold 7.0]"""
import json
import sys


def main() -> int:
    path = sys.argv[1]
    threshold = float(sys.argv[3]) if len(sys.argv) > 3 and sys.argv[2] == "--threshold" else 7.0
    data = json.load(open(path))
    blocking, fixable, unfixed = {}, {}, 0
    for result in data.get("results", []):
        for pkg in result.get("packages", []):
            p = pkg["package"]
            eco = p.get("ecosystem", "")
            sev = {}
            for g in pkg.get("groups", []):
                for i in g.get("ids", []) + g.get("aliases", []):
                    try:
                        sev[i] = float(g.get("max_severity") or 0)
                    except ValueError:
                        sev[i] = 0.0
            for v in pkg.get("vulnerabilities", []):
                fixed = [ev["fixed"] for a in v.get("affected", [])
                         if a.get("package", {}).get("ecosystem") == eco
                         for r in a.get("ranges", []) for ev in r.get("events", []) if "fixed" in ev]
                score = max([sev.get(v["id"], 0.0)] + [sev.get(x, 0.0) for x in v.get("aliases", [])])
                key = (p["name"], p["version"], v["id"])
                if not fixed:
                    unfixed += 1
                    continue
                fixable[key] = (score, fixed[0], eco)
                if score >= threshold:
                    blocking[key] = (score, fixed[0], eco)
    for (name, ver, vid), (score, fix, eco) in sorted(fixable.items()):
        mark = "BLOCK" if (name, ver, vid) in blocking else "warn "
        print(f"{mark} {eco} {name} {ver} {vid} CVSS {score:.1f} -> fixed in {fix}")
    print(f"{len(blocking)} blocking (fix available, CVSS >= {threshold}), {len(fixable)} fixable in total, "
          f"{unfixed} without a fix in this release (reported by osv-scanner only)")
    return 1 if blocking else 0


if __name__ == "__main__":
    sys.exit(main())
