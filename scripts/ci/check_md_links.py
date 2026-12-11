#!/usr/bin/env python3
"""Checks relative links in the repository's Markdown files: the target file or directory must exist and a
`#fragment` must match a heading of the target (GitHub-style anchors). External URLs are not fetched.
Usage: check_md_links.py   (tracked *.md files, via git ls-files). Exit code 1 on broken links."""
import pathlib
import re
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
LINK = re.compile(r"(?<!!)\[[^\]]*\]\(([^)\s]+)(?:\s+\"[^\"]*\")?\)|!\[[^\]]*\]\(([^)\s]+)\)|<img [^>]*src=\"([^\"]+)\"")
FENCE = re.compile(r"^(```|~~~)")


def anchors(md: pathlib.Path) -> set[str]:
    out, counts, fenced = set(), {}, False
    for line in md.read_text(encoding="utf-8").splitlines():
        if FENCE.match(line.strip()):
            fenced = not fenced
            continue
        m = re.match(r"^(#{1,6})\s+(.*?)\s*#*\s*$", line)
        if fenced or not m:
            continue
        text = re.sub(r"`([^`]*)`", r"\1", m.group(2))
        text = re.sub(r"\[([^\]]*)\]\([^)]*\)", r"\1", text)
        slug = re.sub(r"[^\w\- ]", "", text.lower()).replace(" ", "-")
        n = counts.get(slug, 0)
        counts[slug] = n + 1
        out.add(slug if n == 0 else f"{slug}-{n}")
    return out


def main() -> int:
    files = subprocess.run(["git", "-C", str(ROOT), "ls-files", "*.md"], check=True, capture_output=True,
                           text=True).stdout.split()
    errors, cache = [], {}
    for rel in files:
        md = ROOT / rel
        if not md.exists():
            continue
        text, fenced, lines = md.read_text(encoding="utf-8"), False, []
        for line in text.splitlines():
            if FENCE.match(line.strip()):
                fenced = not fenced
                continue
            if not fenced:
                lines.append(line)
        for line in lines:
            for m in LINK.finditer(line):
                target = next(g for g in m.groups() if g)
                if re.match(r"^[a-z][a-z0-9+.-]*:", target) or target.startswith("//"):
                    continue  # external (http, https, mailto, ...)
                path, _, frag = target.partition("#")
                dest = md if not path else (md.parent / path).resolve()
                if not dest.exists():
                    errors.append(f"{rel}: missing target {target}")
                    continue
                if frag and dest.suffix == ".md":
                    if dest not in cache:
                        cache[dest] = anchors(dest)
                    if frag.lower() not in cache[dest]:
                        errors.append(f"{rel}: no heading #{frag} in {dest.relative_to(ROOT)}")
    for e in errors:
        print("ERROR", e)
    print(f"{len(files)} Markdown file(s) checked, {len(errors)} broken link(s)")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
