#!/usr/bin/env python3
"""Draws the wiring pictures of the hardware guides as SVG files. Standard library only.

Usage: scripts/gen_wiring_images.py    # writes docs/images/flow/*.svg

board() draws the terminals of the ESP32-S3-ETH-8DI-8RO in the order printed on its case, so that a guide for the next
device starts from it. Look at the result in a browser before committing it.
"""

import pathlib
from html import escape

ROOT = pathlib.Path(__file__).resolve().parent.parent
INK, SOFT, BAD, GOOD = "#22313d", "#5b7a94", "#b02a2a", "#2e7d4f"
PANEL, CASE, TERMINAL = "#e3edf5", "#1f2a30", "#3f8f5b"
RED, BLACK, YELLOW = "#e04545", "#37474f", "#e6a700"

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


def supply(s, y):
    s.rect(130, y, 210, 80)
    s.lines(235, y + 28, ["Zasilacz sterownika"], anchor="middle", bold=True)
    s.text(235, y + 50, "7–36 V DC", "middle")
    for name, color in (("−", BLACK), ("+", RED)):
        s.text(TX[name], y + 74, name, "middle", bold=True, size=18)
        s.wire([(TX[name], y + 84), (TX[name], 330)], color)


def wiring(out):
    s = Svg(960, 610, "Podłączenie przepływomierza YF-B10 z osobnym źródłem 5 V")
    supply(s, 50)
    p = sensor(s, 430, 30)
    s.text(550, 24, "Przepływomierz", "middle", bold=True)
    s.rect(715, 40, 205, 90, "#e6f3ea", GOOD)
    s.text(817, 66, "Osobne źródło 5 V DC", "middle", bold=True)
    s.text(817, 88, "odizolowane od lewego", "middle", size=14)
    s.text(765, 122, "+", "middle", bold=True, size=18)
    s.text(870, 122, "−", "middle", bold=True, size=18)
    s.wire([(p["yellow"], p["y"]), (p["yellow"], 285), (TX["DI3"], 285), (TX["DI3"], 330)], YELLOW)
    s.wire([(p["black"], p["y"]), (p["black"], 235), (TX["DGND"], 235), (TX["DGND"], 330)], BLACK)
    s.wire([(870, 134), (870, 235), (TX["DGND"], 235)], BLACK)
    s.wire([(p["red"], p["y"]), (p["red"], 185), (765, 185), (765, 134)], RED)
    s.dot(TX["DGND"], 235, BLACK, 9)
    s.text(590, 177, "czerwony, +5 V", fill="#b02a2a", bold=True)
    s.text(568, 226, "czarny, minus", bold=True)
    s.text(500, 310, "żółty, impulsy", "end", "#8a6400", True)
    s.text(TX["COM"], 312, "wolny", "middle", BAD, True, 14)
    board(s, 340, 130, {"DI3": YELLOW, "DGND": BLACK, "−": BLACK, "+": RED})
    s.text(60, 450, "Waveshare ESP32-S3-ETH-8DI-8RO, zaciski wejść u góry", fill="#ffffff", bold=True)
    s.text(40, 506, "DI3 to przykład: może być każde wolne wejście DI bez innej funkcji.")
    s.text(40, 530, "Kropka to połączenie. Czarny przewód czujnika, minus źródła 5 V i DGND łączą się w jednym punkcie.")
    s.text(40, 560, "Nie łącz DGND ani minusa źródła 5 V z minusem zasilacza sterownika.", fill=BAD, bold=True)
    s.text(40, 584, "Nie podłączaj niczego do COM. Podłączaj przy wyłączonym zasilaniu.", fill=BAD, bold=True)
    s.save(out / "wiring.svg")


def power(out):
    s = Svg(960, 400, "Skąd wziąć 5 V dla przepływomierza")
    columns = (
        (20, GOOD, "A. Osobny zasilacz 5 V", ["gniazdko 230 V"], ["zasilacz 5 V DC", "np. ładowarka USB"],
         ["Najprostsze. Wejścia sterownika", "zostają odizolowane."], "TAK"),
        (335, GOOD, "B. Przetwornica izolowana", ["zasilacz sterownika", "np. 24 V DC"], ["przetwornica DC/DC", "24 V → 5 V, „isolated”"],
         ["Jeden zasilacz w skrzynce.", "Wejścia zostają odizolowane."], "TAK"),
        (650, BAD, "C. Przetwornica zwykła", ["zasilacz sterownika", "np. 24 V DC"], ["przetwornica DC/DC", "bez izolacji, np. LM2596"],
         ["Liczy impulsy, ale łączy DGND", "z zasilaczem i znosi izolację."], "NIE NA STAŁE"),
    )
    for x, color, title, first, second, note, verdict in columns:
        s.rect(x, 14, 290, 372, "#f7fafc", color, 10, 'stroke-width="2"')
        s.text(x + 145, 44, title, "middle", bold=True, size=16)
        s.rect(x + 40, 62, 210, 56)
        s.lines(x + 145, 96 if len(first) == 1 else 86, first, anchor="middle")
        s.arrow(x + 145, 118, x + 145, 140, SOFT)
        s.rect(x + 40, 152, 210, 60, "#e6f3ea" if color == GOOD else "#f8e3e3", color)
        s.lines(x + 145, 178, second, anchor="middle", size=14)
        for dx, wire, label in ((-50, RED, "+5 V: czerwony"), (50, BLACK, "minus: czarny")):
            s.wire([(x + 145 + dx, 216), (x + 145 + dx, 244)], wire)
            s.text(x + 145 + dx * 1.35, 266, label, "middle", size=13)
        s.text(x + 212, 284, "i DGND", "middle", size=13)
        s.lines(x + 145, 316, note, anchor="middle", size=14)
        s.text(x + 145, 370, verdict, "middle", color, True, 17)
    s.save(out / "power.svg")


def resistor(s, x, y, h=60):
    s.rect(x - 9, y, 18, h, "#ffffff", INK, 0, 'stroke-width="2"')


def battery(s, x, y):
    """Plus at the top; 20 high."""
    s.line([(x - 22, y), (x + 22, y)], INK, 3)
    s.line([(x - 12, y + 12), (x + 12, y + 12)], INK, 6)


def schematic(out):
    s = Svg(960, 590, "Schemat elektryczny: czujnik, źródło 5 V i wejście DI sterownika")
    top, sig, bot = 120, 220, 450
    s.rect(170, 60, 270, 420, "#fbf7ea", "#b8975a", 10, 'stroke-dasharray="7 5"')
    s.text(305, 86, "Czujnik (budowa typowa)", "middle", bold=True)
    s.rect(600, 60, 340, 420, "#eef4f9", SOFT, 10, 'stroke-dasharray="7 5"')
    s.text(770, 86, "Wejście sterownika (uproszczone)", "middle", bold=True)
    # 5 V source
    s.line([(80, 280), (80, top), (390, top)], RED, 3)
    battery(s, 80, 280)
    s.line([(80, 292), (80, bot), (600, bot)], BLACK, 3)
    s.text(112, 286, "5 V", bold=True)
    s.text(40, 270, "+", "middle", bold=True, size=18)
    s.text(80, 505, "Źródło 5 V", "middle", bold=True)
    s.text(88, 111, "czerwony", fill="#b02a2a", bold=True, size=14)
    s.text(460, bot - 10, "czarny", bold=True, size=14)
    # Hall switch, pull-up and output transistor
    s.rect(195, 270, 90, 60, "#ffffff", INK, 4)
    s.lines(240, 296, ["czujnik", "Halla"], step=18, anchor="middle", size=14)
    s.line([(240, top), (240, 270)])
    s.line([(240, 330), (240, bot)])
    s.line([(285, 300), (350, 300)])
    s.line([(350, 275), (350, 325)], INK, 5)
    s.line([(350, 288), (390, 262), (390, sig)])
    s.line([(350, 312), (390, 338), (390, bot)])
    s.add(f'<polygon points="386,335 371,333 377,323" fill="{INK}"/>')  # NPN: the arrow leaves the emitter
    s.line([(390, top), (390, 140)])
    resistor(s, 390, 140, 50)
    s.line([(390, 190), (390, sig)])
    s.text(376, 170, "rezystor", "end", size=14)
    # Signal
    s.line([(390, sig), (600, sig)], YELLOW, 4)
    s.text(456, sig - 10, "żółty, impulsy", fill="#8a6400", bold=True, size=14)
    # Board side: DI -> resistor -> optocoupler -> isolated supply -> DGND
    s.line([(600, sig), (770, sig), (770, 236)])
    resistor(s, 770, 236, 50)
    s.line([(770, 286), (770, 308)])
    s.line([(748, 308), (792, 308)])
    s.line([(748, 352), (792, 352)])
    for x, up in ((748, True), (792, False)):
        s.line([(x, 308), (x, 352)])
        tip, base = (321, 339) if up else (339, 321)
        s.add(f'<polygon points="{x},{tip} {x - 10},{base} {x + 10},{base}" fill="{RED if up else "#b8c4ca"}"/>')
        s.line([(x - 10, tip), (x + 10, tip)], INK, 3)
    s.line([(770, 352), (770, 380), (680, 380), (680, 404)])
    battery(s, 680, 404)
    s.line([(680, 416), (680, bot), (600, bot)])
    s.text(712, 412, "ok. 5 V, izolowane", size=14)
    s.line([(822, 100), (822, 366)], SOFT, 2, "3 5")
    s.arrow(804, 330, 834, 330, "#e6a700", 2)
    s.text(840, 268, "transoptor", size=14)
    s.line([(858, 306), (858, 354)], INK, 5)
    s.line([(858, 318), (888, 300), (888, 286)])
    s.line([(858, 342), (888, 360), (888, 376)])
    s.text(872, 336, "GPIO", bold=True, size=14)
    s.dot(390, sig)
    s.dot(240, top, r=5)
    s.dot(240, bot, r=5)
    s.dot(390, bot, r=5)
    for y, name in ((130, "COM"), (sig, "DI"), (bot, "DGND")):
        s.add(f'<circle cx="600" cy="{y}" r="9" fill="#ffffff" stroke="{TERMINAL}" stroke-width="4"/>')
        s.text(618, y - 10, name, bold=True, size=14)
    s.text(618, 148, "wolny", fill=BAD, size=14)
    # Current while the transistor conducts
    for a in ((530, sig + 16, 490, sig + 16), (490, bot + 16, 530, bot + 16)):
        s.arrow(*a, GOOD)
    s.text(510, sig + 40, "prąd impulsu", "middle", GOOD, size=14)
    s.text(40, 540, "Tranzystor czujnika przewodzi: prąd płynie z DI przez czujnik do DGND, wejście jest aktywne i świeci jego kontrolka.")
    s.text(40, 566, "Nie przewodzi: żółty ma ok. 5 V, prąd nie płynie. Bez połączenia czarnego z DGND obwód jest zawsze otwarty.")
    s.save(out / "schematic.svg")


def bench(out):
    s = Svg(960, 700, "Próba na stole: czujnik zasilany z pinu 5 V płytki")
    supply(s, 50)
    p = sensor(s, 560, 30)
    s.text(680, 24, "Przepływomierz", "middle", bold=True)
    s.wire([(TX["−"], 235), (TX["DGND"], 235), (TX["DGND"], 330)], BLACK)
    s.wire([(p["black"], p["y"]), (p["black"], 235)], BLACK)
    s.wire([(p["yellow"], p["y"]), (p["yellow"], 285), (TX["DI3"], 285), (TX["DI3"], 330)], YELLOW)
    for x in (TX["−"], p["black"]):
        s.dot(x, 235, BLACK, 9)
    s.text(320, 224, "minus połączony z DGND", bold=True)
    s.text(570, 310, "żółty", "end", "#8a6400", True)
    board(s, 340, 260, {"DI3": YELLOW, "DGND": BLACK, "−": BLACK, "+": RED})
    s.wire([(p["red"], p["y"]), (p["red"], 185), (936, 185), (936, 498), (850, 498)], RED)
    s.text(755, 177, "czerwony, 5 V", fill="#b02a2a", bold=True)
    s.text(TX["COM"], 312, "wolny", "middle", BAD, True, 14)
    for r, row in enumerate(HEADER):
        for i, name in enumerate(row):
            x, y = 408 + i * 34, 460 + r * 38
            hot = r == 1 and i == 13
            s.rect(x - 10, y - 10, 20, 20, RED if hot else "#55636b", "#ffffff" if hot else "none", 3)
            s.text(x, y - 16 if r == 0 else y + 27, name, "middle", "#ffffff" if name == "5V" else "#90a4ae", name == "5V", 12)
    s.text(60, 470, "Listwa pinów na płytce,", fill="#ffffff", bold=True)
    s.text(60, 492, "5 V: dwa ostatnie piny", fill="#ffffff")
    s.text(60, 514, "w rzędzie dalej od zacisków", fill="#ffffff")
    s.text(60, 576, "Pinów SDA, SCL i 3V3 nie używać.", fill="#ff9e9e")
    s.text(40, 636, "Tylko do sprawdzenia na stole. Połączenie minusa zasilacza z DGND znosi izolację wejść,", fill=BAD, bold=True)
    s.text(40, 660, "a pin 5 V jest wprost na płytce sterownika: w instalacji użyj osobnego źródła 5 V.", fill=BAD, bold=True)
    s.save(out / "bench.svg")


def pipe(out):
    s = Svg(960, 400, "Miejsce przepływomierza w rurze")
    y = 150
    s.rect(20, y - 13, 800, 26, "#b9d8ee", "#5b93b8", 0)
    s.arrow(26, y, 62, y, "#2f6f9c", 4)
    s.text(24, y - 26, "woda", fill="#2f6f9c", bold=True)
    s.rect(120, y - 26, 60, 52, "#d9e2e8", SOFT, 6)
    s.line([(150, y - 26), (150, y - 50)], SOFT, 5)
    s.line([(126, y - 50), (174, y - 50)], BAD, 8)
    s.rect(240, y - 28, 70, 44, "#d9e2e8", SOFT, 6)
    s.add(f'<path d="M252 {y + 16} H298 L290 {y + 76} H260 Z" fill="#eef4f9" stroke="{SOFT}" stroke-width="2"/>')
    for i in range(4):
        s.line([(260, y + 26 + i * 12), (290, y + 26 + i * 12)], SOFT, 1)
    sensor(s, 430, y - 40)
    s.rect(790, 60, 34, 200, "#b9d8ee", "#5b93b8", 6)
    for i in range(3):
        vy = 84 + i * 66
        s.rect(824, vy - 9, 110, 18, "#b9d8ee", "#5b93b8", 0)
        s.rect(850, vy - 18, 44, 36, "#d9e2e8", SOFT, 5)
        s.text(872, vy + 6, f"K{i + 1}", "middle", bold=True, size=14)
    for n, x, ty, label in ((1, 150, 210, "zawór odcinający"), (2, 275, 250, "filtr"), (3, 550, 250, "przepływomierz"), (4, 845, 288, "zawory sekcji")):
        s.dot(x, ty, INK, 13)
        s.text(x, ty + 5, str(n), "middle", "#ffffff", True)
        s.text(x, ty + 32, label, "middle", bold=True)
    for x1, x2, label in ((318, 422, "prosta rura"), (678, 782, "prosta rura")):
        s.line([(x1, y - 34), (x1, y - 46), (x2, y - 46), (x2, y - 34)], SOFT)
        s.text((x1 + x2) / 2, y - 54, label, "middle", size=14)
    s.text(550, 60, "strzałka na korpusie = kierunek wody", "middle", GOOD, True, 14)
    s.text(20, 346, "Czujnik przed wszystkimi zaworami sekcji mierzy wodę każdej z nich. Filtr chroni turbinkę przed piaskiem.")
    s.text(20, 372, "Złącza elektryczne umieść w szczelnej puszce, przewód z dala od kabli elektrozaworów.")
    s.save(out / "pipe.svg")


if __name__ == "__main__":
    flow = ROOT / "docs" / "images" / "flow"
    for draw in (wiring, power, schematic, bench, pipe):
        draw(flow)
