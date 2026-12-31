#!/usr/bin/env python3
"""Draws the wiring pictures of the hardware guides as SVG files. Standard library only.

Usage: scripts/gen_wiring_images.py    # writes docs/images/flow/*.svg and docs/images/wiring/*.svg

board() in svgdraw.py draws the terminals of the ESP32-S3-ETH-8DI-8RO in the order printed on its case, so that a guide for
the next device starts from it. Look at the result in a browser before committing it.
"""

from svgdraw import (AMBER, BAD, BLACK, BLUE, CASE, GOOD, HEADER, INK, ORANGE, PURPLE, RED, ROOT, SOFT, TERMINAL, TX, YELLOW, Svg,
                     board, relay_x, relays, sensor)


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


def overview(out):
    s = Svg(960, 700, "Cała instalacja na jednym rysunku")
    s.rect(330, 250, 300, 170, CASE, CASE, 12)
    s.text(480, 312, "Sterownik GardenControl", "middle", "#ffffff", True, 17)
    s.lines(480, 340, ["Waveshare ESP32-S3-ETH-8DI-8RO", "harmonogram, zabezpieczenia,", "panel WWW"], anchor="middle",
            fill="#c9d3d8", size=14)
    s.box(20, 30, 230, 64, ["Zasilacz 12 lub 24 V DC", "tylko dla sterownika"])
    s.path([(250, 62), (380, 62), (380, 241)], RED, 4)
    s.number(380, 160, 1)
    s.box(430, 30, 230, 64, ["Przyciski i czujnik", "STOP, uzbrojenie, deszcz"])
    s.path([(545, 94), (545, 241)], GOOD, 4)
    s.number(545, 160, 3)
    s.box(710, 30, 230, 64, ["Przepływomierz", "z osobnym źródłem 5 V"])
    s.path([(825, 94), (825, 200), (600, 200), (600, 241)], YELLOW, 4)
    s.number(710, 200, 4)
    s.box(20, 250, 230, 64, ["Moduł RS485", "8 wejść 4–20 mA"])
    s.path([(250, 282), (321, 282)], BLUE, 4)
    s.number(285, 282, 5)
    s.box(20, 376, 230, 64, ["Czujniki 4–20 mA", "np. ciśnienie wody"])
    s.path([(135, 376), (135, 323)], BLUE, 4)
    s.box(710, 250, 230, 64, ["Router w domu", "kabel LAN albo Wi-Fi"])
    s.path([(639, 282), (701, 282)], SOFT, 4, both=True)
    s.number(670, 282, 6)
    s.box(710, 376, 230, 64, ["Wyświetlacz OLED", "obok sterownika"])
    s.path([(630, 408), (701, 408)], SOFT, 4)
    s.number(666, 408, 7)
    s.box(20, 500, 230, 64, ["Transformator 24 V AC", "tylko dla zaworów"], "warn")
    s.box(290, 500, 150, 64, ["Wyłącznik", "zaworów"], "bad")
    s.path([(250, 532), (281, 532)], ORANGE, 4)
    s.path([(440, 532), (480, 532), (480, 429)], ORANGE, 4)
    s.number(480, 476, 2)
    s.box(560, 500, 380, 64, ["Elektrozawory sekcji 24 V AC, do 8 sztuk", "jeden może być zaworem głównym"], "water")
    s.path([(560, 420), (560, 460), (750, 460), (750, 491)], PURPLE, 4)
    s.text(20, 610, "Numery odpowiadają rozdziałom instrukcji. Do podlewania potrzebne są tylko 1, 2 i wyłącznik; reszta jest opcjonalna.")
    s.text(20, 640, "Wyłącznik zaworów jest obowiązkowy: po niektórych awariach program nie może wyłączyć przekaźnika.",
           fill=BAD, bold=True, size=14)
    s.text(20, 668, "Dwa osobne zasilania: sterownik na prądzie stałym (DC), zawory na przemiennym (AC). Nie zamieniaj ich.",
           fill=BAD, bold=True, size=14)
    s.save(out / "overview.svg")


def supply_and_network(out):
    s = Svg(960, 520, "Zasilanie i sieć")
    s.box(40, 30, 230, 80, ["Zasilacz DC", "12 V albo 24 V"])
    s.text(258, 52, "+", "end", bold=True, size=18)
    s.text(258, 100, "−", "end", bold=True, size=18)
    s.wire([(272, 46), (TX["+"], 46), (TX["+"], 230)], RED)
    s.wire([(TX["−"], 112), (TX["−"], 230)], BLACK)
    s.box(400, 30, 250, 80, ["Router", "adres nadaje DHCP"])
    s.box(710, 30, 210, 80, ["Antena Wi-Fi", "tylko gdy używasz Wi-Fi"])
    s.wire([(525, 112), (525, 170), (830, 170), (830, 238)], SOFT)
    s.wire([(886, 112), (886, 238)], SOFT)
    s.text(540, 158, "kabel LAN", bold=True, size=14)
    board(s, 240, 130, {"+": RED, "−": BLACK})
    s.text(60, 350, "Gniazda USB, LAN i anteny są na tej samej krawędzi, po prawej stronie zacisków", fill="#ffffff", bold=True)
    s.text(40, 408, "Zakres: 7–36 V DC, zalecane 12 albo 24 V. Pobór przy 12 V: około 0,1 A, z jednym przekaźnikiem 0,14 A.")
    s.text(40, 432, "Ethernet i Wi-Fi mogą działać razem: kabel jest pierwszy, Wi-Fi zapasem. Można też używać tylko jednego z nich.")
    s.text(40, 464, "Nie zasilaj płytki jednocześnie z zacisków i z USB. Przed podłączeniem USB odłącz zasilacz.", fill=BAD, bold=True)
    s.text(40, 490, "Nigdy nie podłączaj tu 24 V AC z transformatora zaworów.", fill=BAD, bold=True)
    s.save(out / "power-network.svg")


def terminals(out):
    s = Svg(960, 640, "Zaciski sterownika")
    groups = (("PE", "A+", "RS485", "moduł czujników", BLUE), ("−", "+", "Zasilanie", "7–36 V DC", RED),
              ("DI8", "DI1", "Wejścia DI1–DI8", "przyciski, deszcz, przepływomierz", GOOD), ("DGND", "COM", "Wspólne wejść", "DGND: drugi przewód", INK))
    for a, b, title, note, color in groups:
        x1, x2 = TX[a] - 20, TX[b] + 20
        s.line([(x1, 118), (x1, 104), (x2, 104), (x2, 118)], color, 3)
        x = (x1 + x2) / 2 + {"DGND": 34, "PE": -10, "−": 10}.get(a, 0)
        s.text(x, 70, title, "middle", color, True)
        s.text(x, 90, note, "middle", size=13 if a != "DI8" else 14)
    board(s, 140, 300, {})
    s.text(480, 250, "Waveshare ESP32-S3-ETH-8DI-8RO", "middle", "#ffffff", True, 18)
    s.text(480, 276, "widok z przodu, zaciski wejść u góry", "middle", "#c9d3d8")
    relays(s, 440, {})
    for ch in range(1, 9):
        s.line([(relay_x(ch, "NO") - 14, 456), (relay_x(ch, "NO") - 14, 466), (relay_x(ch, "NC") + 14, 466), (relay_x(ch, "NC") + 14, 456)], PURPLE, 2)
        s.text(relay_x(ch, "COM"), 486, f"K{ch}", "middle", PURPLE, True)
    s.text(480, 518, "Przekaźniki K1–K8: jeden kanał to jedna sekcja albo zawór główny", "middle", PURPLE, True)
    s.text(40, 556, "COM: zasilanie zaworu.  NO: do zaworu, połączone z COM tylko podczas podlewania.  NC: nie używać do zaworów.")
    s.text(40, 580, "Kolejność NO, COM, NC odczytano z obudowy. Sprawdź miernikiem: bez podlewania COM–NO nie przewodzi.")
    s.text(40, 610, "COM przy wejściach i COM przekaźników to różne zaciski. COM przy wejściach zostaw wolny.", fill=BAD, bold=True)
    s.save(out / "terminals.svg")


def coil(s, x, y, color, side=1):
    """A vertical transformer winding, 80 high."""
    d = f"M{x} {y} " + " ".join(f"a10 10 0 0 {1 if side > 0 else 0} 0 20" for _ in range(4))
    s.add(f'<path d="{d}" fill="none" stroke="{color}" stroke-width="3"/>')


def valves(out):
    s = Svg(960, 690, "Podłączenie elektrozaworów 24 V AC")
    used = {}
    for ch in (1, 2, 3, 8):
        used[(ch, "COM")], used[(ch, "NO")] = ORANGE, PURPLE
    s.rect(40, 20, 880, 130, CASE, CASE, 10)
    s.text(480, 52, "Sterownik, dolny rząd zacisków (przekaźniki)", "middle", "#ffffff", True)
    relays(s, 150, used)
    bus, back = 205, 440
    s.wire([(relay_x(8, "COM"), bus), (relay_x(1, "COM"), bus)], ORANGE)
    s.wire([(525, bus), (525, 335), (510, 335)], ORANGE)
    s.wire([(relay_x(8, "NO"), back), (relay_x(1, "NO"), back)], BLUE)
    for ch, name in ((8, "zawór główny"), (3, "sekcja 3"), (2, "sekcja 2"), (1, "sekcja 1")):
        x = relay_x(ch, "NO")
        s.wire([(relay_x(ch, "COM"), 157), (relay_x(ch, "COM"), bus)], ORANGE)
        s.dot(relay_x(ch, "COM"), bus, ORANGE)
        s.wire([(x, 157), (x, 300)], PURPLE)
        s.wire([(x, 370), (x, back)], BLUE)
        s.dot(x, back, BLUE)
        s.box(x - 45, 304, 90, 62, ["Zawór", f"K{ch}"], "water")
        s.text(x if ch != 8 else 20, 474, name if ch != 8 else "zawór główny (opcja)", "middle" if ch != 8 else "start", size=14)
    s.dot(525, bus, ORANGE)
    s.box(150, 300, 150, 74, ["Transformator", "230 V → 24 V AC"], "warn", 14)
    s.wire([(300, 335), (318, 335)], ORANGE)
    s.box(320, 312, 70, 46, ["bezpiecznik"], "white", 11, False)
    s.wire([(392, 335), (410, 335)], ORANGE)
    s.box(412, 302, 96, 66, ["WYŁĄCZNIK", "zaworów"], "bad", 13)
    s.wire([(225, 378), (225, back)], BLUE)
    s.dot(225, back, BLUE)
    s.text(300, 194, "24 V AC do zacisków COM", "middle", "#a85510", True, 14)
    s.text(420, 430, "wspólny powrót wszystkich zaworów", "middle", "#2a6cb5", True, 14)
    s.text(658, 262, "z NO", "middle", PURPLE, True, 14)
    s.text(40, 516, "Pokazano trzy sekcje. Pozostałe podłącza się tak samo: COM do wspólnego zasilania, NO do zaworu, zawór do powrotu.")
    s.text(40, 540, "Wyłącznik zaworów odcina wodę nawet wtedy, gdy przekaźnik się sklei albo sterownik się zawiesi.")
    s.text(40, 572, "Nie pomijaj wyłącznika. Transformator 24 V AC nie może zasilać sterownika.", fill=BAD, bold=True)
    s.text(40, 596, "Podłączenie 230 V zleć elektrykowi. Moc transformatora i bezpiecznik dobierz do swoich zaworów.", fill=BAD, bold=True)
    s.text(40, 620, "Pompy nie podłączaj wprost do przekaźnika, tylko przez odpowiedni stycznik.", fill=BAD, bold=True)
    s.text(40, 656, "Stan: podłączenie według dokumentacji. Z prawdziwymi zaworami i wodą jeszcze niesprawdzone.", fill=AMBER, bold=True)
    s.save(out / "valves.svg")


def valves_schematic(out):
    s = Svg(960, 470, "Schemat obwodu elektrozaworów")
    top, bot = 80, 340
    s.text(40, 190, "230 V", bold=True)
    s.text(40, 210, "AC", bold=True)
    s.line([(100, 170), (150, 170)])
    s.line([(100, 250), (150, 250)])
    coil(s, 150, 170, INK, 1)
    s.line([(172, 165), (172, 255)], INK, 2)
    s.line([(180, 165), (180, 255)], INK, 2)
    coil(s, 202, 170, INK, -1)
    s.text(176, 285, "T1", "middle", bold=True)
    s.line([(202, 170), (202, top), (250, top)], ORANGE, 3)
    s.rect(250, top - 9, 56, 18, "#ffffff", INK, 0, 'stroke-width="2"')
    s.line([(244, top), (312, top)], INK, 2)
    s.text(278, top - 20, "F1", "middle", bold=True)
    s.line([(306, top), (366, top)], ORANGE, 3)
    s.dot(366, top, INK, 4)
    s.line([(366, top), (412, top - 22)], BAD, 4)
    s.dot(416, top, INK, 4)
    s.text(391, top - 36, "S1", "middle", BAD, True)
    s.line([(416, top), (800, top)], ORANGE, 3)
    s.line([(202, 250), (202, bot), (800, bot)], BLUE, 3)
    for x, k, label in ((520, "K1", "sekcja 1"), (660, "K2", "sekcja 2"), (800, "K8", "zawór główny")):
        s.dot(x, top, ORANGE, 5)
        s.dot(x, bot, BLUE, 5)
        s.line([(x, top), (x, 118)], ORANGE, 3)
        s.dot(x, 118, INK, 4)
        s.dot(x, 162, INK, 4)
        s.line([(x, 162), (x - 22, 122)], INK, 4)
        s.text(x + 14, 122, "COM", size=13)
        s.text(x + 14, 168, "NO", size=13)
        s.text(x - 34, 148, k, "end", bold=True)
        s.line([(x, 162), (x, 220)], PURPLE, 3)
        s.rect(x - 24, 220, 48, 60, "#dcedf8", INK, 0, 'stroke-width="2"')
        s.line([(x - 24, 280), (x + 24, 220)], INK, 2)
        s.line([(x, 280), (x, bot)], BLUE, 3)
        s.text(x + 34, 256, label, size=14)
    s.text(40, 385, "T1 transformator 24 V AC, F1 bezpiecznik, S1 wyłącznik zaworów, K1–K8 styki przekaźników, prostokąt: cewka zaworu.")
    s.text(40, 411, "Styk zwiera COM z NO tylko podczas podlewania. Sterownik włącza naraz jedną sekcję i, jeśli jest, zawór główny.")
    s.text(40, 443, "Cewki na prąd przemienny zabezpiecza się warystorem lub układem RC. Zwykłej diody nie wolno użyć.", fill=BAD, bold=True)
    s.save(out / "valves-schematic.svg")


def inputs(out):
    s = Svg(960, 640, "Podłączenie przycisków i czujnika deszczu")
    common = 40
    s.wire([(300, 80), (300, common), (880, common), (880, 300), (TX["DGND"], 300), (TX["DGND"], 340)], BLACK)
    devices = ((300, "Czujnik deszczu", "styk NO lub NC", "DI4", BLUE, 290, False), (500, "Uzbrojenie", "przycisk NO", "DI2", GOOD, 260, False),
               (700, "STOP", "przycisk NO lub NC", "DI1", RED, 275, True))
    for x, name, kind, di, color, turn, _ in devices:
        if x != 300:
            s.wire([(x, common), (x, 80)], BLACK)
            s.dot(x, common, BLACK)
        s.wire([(x, 196), (x, turn), (TX[di], turn), (TX[di], 340)], color)
        s.rect(x - 85, 82, 170, 112, "#f7fafc", color, 8, 'stroke-width="2"')
        s.text(x - 72, 112, name, bold=True)
        s.text(x - 72, 180, kind, size=13)
        s.dot(x + 66, 132, INK, 4)
        s.dot(x + 66, 168, INK, 4)
        s.line([(x + 66, 168), (x + 48, 136)], INK, 4)
    s.text(590, 28, "wspólny przewód do DGND", "middle", bold=True, size=14)
    s.text(TX["COM"], 322, "wolny", "middle", BAD, True, 14)
    board(s, 350, 120, {"DI1": RED, "DI2": GOOD, "DI4": BLUE, "DGND": BLACK})
    s.text(60, 452, "Każde urządzenie to zwykły styk między wybranym DI a DGND, bez dodatkowego napięcia", fill="#ffffff", bold=True)
    s.text(40, 506, "Numery wejść są przykładem. Funkcję każdego wejścia wybierasz w panelu: Konfiguracja → Wejścia.")
    s.text(40, 530, "NO: styk zwiera po naciśnięciu. NC: styk rozwiera, w panelu zaznacz „Styk NC (odwróć)”.")
    s.text(40, 554, "Dla STOP lepszy jest NC: przerwany przewód zatrzyma podlewanie. Przy NO przycisk po prostu przestałby działać.")
    s.text(40, 578, "Uzbrojenie musi mieć styk NO i działa po przytrzymaniu przez 1 s.")
    s.text(40, 610, "Nie podawaj na wejścia 24 V AC z obwodu zaworów. Przycisk STOP nie zastępuje wyłącznika zaworów.", fill=BAD, bold=True)
    s.save(out / "inputs.svg")


def rs485(out):
    s = Svg(960, 590, "Podłączenie modułów RS485")
    a, b = 262, 222
    s.box(30, 14, 200, 74, ["Zasilacz 7–36 V DC", "np. ten od sterownika"])
    s.wire([(232, 30), (740, 30)], RED)
    s.wire([(232, 56), (780, 56)], BLACK)
    s.wire([(TX["A+"], 330), (TX["A+"], a), (800, a)], YELLOW)
    s.wire([(TX["B−"], 330), (TX["B−"], b), (740, b)], BLUE)
    for x, name, addr in ((330, "Moduł 1", "adres 2"), (670, "Moduł 2", "adres 3")):
        s.wire([(x + 70, 30), (x + 70, 92)], RED)
        s.wire([(x + 110, 56), (x + 110, 92)], BLACK)
        s.wire([(x + 70, 188), (x + 70, b)], BLUE)
        s.wire([(x + 130, 188), (x + 130, a)], YELLOW)
        s.rect(x, 94, 230, 92, CASE, CASE, 8)
        s.text(x + 70, 110, "+", "middle", "#ffffff", True)
        s.text(x + 110, 110, "GND", "middle", "#ffffff", size=12)
        s.text(x + 115, 136, name, "middle", "#ffffff", True)
        s.text(x + 115, 156, "8 wejść analogowych, " + addr, "middle", "#c9d3d8", size=12)
        s.text(x + 70, 179, "B−", "middle", "#ffffff", True, 13)
        s.text(x + 130, 179, "A+", "middle", "#ffffff", True, 13)
    for x in (400,):
        s.dot(x, 30, RED)
        s.dot(x + 40, 56, BLACK)
        s.dot(x, b, BLUE)
        s.dot(x + 60, a, YELLOW)
    s.text(560, b - 10, "B−", "middle", "#2a6cb5", True)
    s.text(560, a + 22, "A+", "middle", AMBER, True)
    board(s, 340, 110, {"A+": YELLOW, "B−": BLUE})
    s.text(300, 430, "A do A, B do B, jeden moduł za drugim", fill="#ffffff", bold=True)
    s.text(40, 486, "Nowy moduł ma zwykle adres 1, więc podłączaj je po jednym: „Szukaj”, „Dodaj”, dopiero potem następny.")
    s.text(40, 510, "Magistrala to jedna linia, nie gwiazda. Najlepsza jest skrętka: A i B w jednej parze.")
    s.text(40, 534, "Długi przewód lub niestabilne odczyty: włącz rezystor 120 Ω (zworka) na obu końcach linii.")
    s.text(40, 566, "Stan: na płytce działa jeden moduł Waveshare 25821. Dwóch modułów naraz jeszcze nie sprawdzono.", fill=AMBER, bold=True)
    s.save(out / "rs485.svg")


def current_loop(out):
    s = Svg(960, 500, "Podłączenie czujnika 4–20 mA do modułu RS485")
    s.box(30, 60, 190, 120, ["Zasilacz", "24 V DC"])
    s.text(208, 96, "+", "end", bold=True, size=18)
    s.text(208, 156, "−", "end", bold=True, size=18)
    s.rect(620, 40, 300, 300, CASE, CASE, 10)
    s.text(800, 184, "Moduł 8 wejść 4–20 mA", "middle", "#ffffff", True)
    s.text(800, 206, "Waveshare 25821", "middle", "#c9d3d8", size=14)
    rows = {"7~36V": 90, "GND": 150, "AI1+": 230, "AI1−": 300}
    s.wire([(224, 90), (616, 90)], RED)
    s.wire([(224, 150), (616, 150)], BLACK)
    s.wire([(350, 90), (350, 206)], RED)
    s.dot(350, 90, RED, 8)
    s.wire([(454, 250), (510, 250), (510, 230), (616, 230)], GOOD)
    s.wire([(616, 300), (560, 300), (560, 150)], BLACK)
    s.dot(560, 150, BLACK, 8)
    s.rect(300, 208, 152, 84, "#d9e2e8", SOFT, 8)
    s.text(376, 246, "Czujnik", "middle", bold=True)
    s.text(376, 268, "dwuprzewodowy", "middle", size=14)
    s.text(336, 226, "+", "middle", bold=True)
    s.text(440, 256, "−", "middle", bold=True)
    s.rect(330, 292, 92, 40, "#b9d8ee", "#5b93b8", 0)
    s.text(376, 318, "rura", "middle", size=14)
    for name, y in rows.items():
        s.rect(612, y - 15, 30, 30, TERMINAL, "#ffffff", 4, 'stroke-width="2"')
        s.text(652, y + 6, name, fill="#ffffff", bold=True, size=14)
    s.text(470, 80, "zasilanie", "middle", "#b02a2a", True, 14)
    s.text(500, 274, "4–20 mA", "middle", GOOD, True, 14)
    s.text(40, 376, "Prąd płynie z zasilacza przez czujnik do AI1+ i wraca z AI1− do minusa. Większe ciśnienie to większy prąd.")
    s.text(40, 400, "Poniżej 4 mA sterownik zgłasza przerwany przewód. Zworka wejścia w module: pozycja ON (pomiar prądu).")
    s.text(40, 432, "Nigdy nie łącz plusa zasilacza wprost z AI1+: zbyt duży prąd może uszkodzić wejście.", fill=BAD, bold=True)
    s.text(40, 464, "Sprawdzone na płytce z czujnikiem ciśnienia 0–16 bar. Czujniki trzy- i czteroprzewodowe łączy się inaczej.",
           fill=AMBER, bold=True, size=14)
    s.save(out / "current-loop.svg")


if __name__ == "__main__":
    images = ROOT / "docs" / "images"
    for draw in (wiring, power, schematic, bench, pipe):
        draw(images / "flow")
    for draw in (overview, terminals, supply_and_network, valves, valves_schematic, inputs, rs485, current_loop):
        draw(images / "wiring")
