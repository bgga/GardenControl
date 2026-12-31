"""Small SVG helpers shared by scripts/gen_wiring_images.py and scripts/gen_concept_images.py. Standard library only."""

import pathlib
from html import escape

ROOT = pathlib.Path(__file__).resolve().parent.parent
INK, SOFT, BAD, GOOD = "#22313d", "#5b7a94", "#b02a2a", "#2e7d4f"
PANEL, CASE, TERMINAL = "#e3edf5", "#1f2a30", "#3f8f5b"
RED, BLACK, YELLOW = "#e04545", "#37474f", "#e6a700"

ORANGE, PURPLE, BLUE, AMBER = "#d9731a", "#8e44ad", "#2f7fd6", "#8a6400"
KINDS = {"plain": (PANEL, SOFT, INK), "ok": ("#e6f3ea", GOOD, INK), "bad": ("#f8e3e3", BAD, INK), "warn": ("#fdf3dc", "#c99a1e", INK),
         "dark": (CASE, CASE, "#ffffff"), "white": ("#ffffff", SOFT, INK), "water": ("#dcedf8", "#5b93b8", INK)}

# Left to right with the input terminals at the top (print on the case).
TERMINALS = (("PE", "B−", "A+"), ("−", "+"), ("DI8", "DI7", "DI6", "DI5", "DI4", "DI3", "DI2", "DI1", "DGND", "COM"))
PITCH = 46
# The 2x14 pin header in the same position: the row next to the terminals, then the far one (docs/HARDWARE.md).
HEADER = (("3", "2", "1", "0", "G", "3V3", "Rx", "Tx", "G", "3V3", "DN", "DP", "G", "Vbus"),
          ("48", "47", "45", "21", "G", "3V3", "SDA", "SCL", "G", "3V3", "G", "G", "5V", "5V"))


def terminal_x():
    x, out = 93, {}
    for group in TERMINALS:
        for name in group:
            out[name] = x
            x += PITCH
        x += 16
    return out


TX = terminal_x()


class Svg:
    def __init__(self, width, height, title):
        self.head = (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {width} {height}" '
                     'font-family="DejaVu Sans, Arial, sans-serif" font-size="15">')
        self.parts = [f"<title>{escape(title)}</title>", f'<rect width="{width}" height="{height}" fill="#ffffff"/>']

    def add(self, s):
        self.parts.append(s)

    def rect(self, x, y, w, h, fill=PANEL, stroke=SOFT, rx=8, extra=""):
        self.add(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{rx}" fill="{fill}" stroke="{stroke}" {extra}/>')

    def text(self, x, y, s, anchor="start", fill=INK, bold=False, size=15):
        weight = ' font-weight="bold"' if bold else ""
        self.add(f'<text x="{x}" y="{y}" text-anchor="{anchor}" fill="{fill}" font-size="{size}"{weight}>{escape(s)}</text>')

    def lines(self, x, y, rows, step=21, **kw):
        for i, row in enumerate(rows):
            self.text(x, y + i * step, row, **kw)

    def wire(self, points, color, width=5):
        """The white outline keeps crossing wires apart: a connection always has a dot."""
        d = "M" + " L".join(f"{x} {y}" for x, y in points)
        for c, w in (("#ffffff", width + 4), (color, width)):
            self.add(f'<path d="{d}" fill="none" stroke="{c}" stroke-width="{w}" stroke-linejoin="round" stroke-linecap="round"/>')

    def line(self, points, color=INK, width=2, dash=""):
        d = "M" + " L".join(f"{x} {y}" for x, y in points)
        dashed = f' stroke-dasharray="{dash}"' if dash else ""
        self.add(f'<path d="{d}" fill="none" stroke="{color}" stroke-width="{width}"{dashed}/>')

    def dot(self, x, y, color=INK, r=7):
        self.add(f'<circle cx="{x}" cy="{y}" r="{r}" fill="{color}"/>')

    def arrow(self, x1, y1, x2, y2, color=INK, width=3):
        """Horizontal or vertical."""
        self.line([(x1, y1), (x2, y2)], color, width)
        s, dx, dy = 9, (x2 > x1) - (x2 < x1), (y2 > y1) - (y2 < y1)
        p = [(x2 + dx * s, y2 + dy * s), (x2 - dy * s * 0.8, y2 + dx * s * 0.8), (x2 + dy * s * 0.8, y2 - dx * s * 0.8)]
        self.add(f'<polygon points="{" ".join(f"{a:g},{b:g}" for a, b in p)}" fill="{color}"/>')

    def box(self, x, y, w, h, rows, kind="plain", size=15, title=True):
        """A block with centred text; the first row is bold when title is set."""
        fill, stroke, ink = KINDS[kind]
        self.rect(x, y, w, h, fill, stroke)
        step = size + 6
        top = y + h / 2 - (len(rows) - 1) * step / 2 + size * 0.36
        for i, row in enumerate(rows):
            self.text(x + w / 2, round(top + i * step, 1), row, "middle", ink, title and i == 0, size)

    def path(self, points, color=INK, width=3, dash="", both=False):
        """A line along horizontal and vertical segments with an arrowhead at its end, or at both ends."""
        s = 9
        ends = [(points[-2], points[-1])] + ([(points[1], points[0])] if both else [])
        pts, heads = list(points), []
        for (x1, y1), (x2, y2) in ends:
            dx, dy = (x2 > x1) - (x2 < x1), (y2 > y1) - (y2 < y1)
            heads.append([(x2, y2), (x2 - dx * s - dy * s * 0.8, y2 - dy * s + dx * s * 0.8),
                          (x2 - dx * s + dy * s * 0.8, y2 - dy * s - dx * s * 0.8)])
            pts[pts.index((x2, y2))] = (x2 - dx * s, y2 - dy * s)
        self.line(pts, color, width, dash)
        for h in heads:
            self.add(f'<polygon points="{" ".join(f"{a:g},{b:g}" for a, b in h)}" fill="{color}"/>')

    def number(self, x, y, n, color=INK):
        self.dot(x, y, color, 13)
        self.text(x, y + 5, str(n), "middle", "#ffffff", True)

    def save(self, path):
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(self.head + "\n" + "\n".join(self.parts) + "\n</svg>\n", encoding="utf-8")
        print(path.relative_to(ROOT))


def board(s, y, height, used):
    """The case seen from the front, input terminals at the top edge. used: terminal -> wire colour."""
    s.rect(40, y, 880, height, CASE, CASE, 10)
    for name, x in TX.items():
        color = used.get(name)
        s.rect(x - 21, y - 14, 42, 44, TERMINAL, "#ffffff" if color else "#2f6d46", 4, 'stroke-width="2"')
        s.add(f'<circle cx="{x}" cy="{y + 8}" r="11" fill="{color or "#c9d3d8"}" stroke="#ffffff" stroke-width="1.5"/>')
        s.text(x, y + 50, name, "middle", "#ffffff" if color else "#90a4ae", bool(color), 14)
    s.text(TX["B−"], y + 72, "RS485", "middle", "#90a4ae", size=13)
    s.text((TX["−"] + TX["+"]) / 2, y + 72, "7–36 V", "middle", "#ffffff", size=13)
    s.text(858, y + 24, "USB, LAN,", "middle", "#90a4ae", size=13)
    s.text(858, y + 42, "antena", "middle", "#90a4ae", size=13)


def sensor(s, x, y):
    """The YF-B10 with its wires downwards; returns the wire positions."""
    s.rect(x + 20, y + 18, 200, 44, "#c9a24b", "#8a6a23", 4)
    for hx in (x, x + 200):
        s.rect(hx, y + 8, 40, 64, "#d9b661", "#8a6a23", 5)
    s.rect(x + 62, y + 54, 116, 56, CASE, "#000000", 6)
    s.text(x + 120, y + 88, "YF-B10", "middle", "#ffffff", True)
    s.arrow(x + 70, y + 38, x + 160, y + 38, "#5d4512")
    return {"yellow": x + 86, "black": x + 120, "red": x + 154, "y": y + 110}


RELAY_PITCH = 34
# Contact order read from the symbols printed on the case; to be confirmed with a meter before wiring valves.
CONTACTS = ("NO", "COM", "NC")


def relay_x(channel, contact):
    """Relay terminals at the bottom edge of the case, CH8 on the left."""
    return 65 + (8 - channel) * 108 + CONTACTS.index(contact) * RELAY_PITCH


def relays(s, y, used):
    """The lower terminal row; y is the bottom edge of the case. used: (channel, contact) -> wire colour."""
    for ch in range(1, 9):
        hot = any((ch, c) in used for c in CONTACTS)
        s.text(relay_x(ch, "COM"), y - 62, f"CH{ch}", "middle", "#ffffff" if hot else "#90a4ae", hot, 14)
        for c in CONTACTS:
            x, color = relay_x(ch, c), used.get((ch, c))
            s.text(x, y - 40, c, "middle", "#ffffff" if color else "#90a4ae", bool(color), 11)
            s.rect(x - 16, y - 32, 32, 38, TERMINAL, "#ffffff" if color else "#2f6d46", 4, 'stroke-width="2"')
            s.add(f'<circle cx="{x}" cy="{y - 13}" r="9" fill="{color or "#c9d3d8"}" stroke="#ffffff" stroke-width="1.5"/>')
