#!/usr/bin/env python3
"""Draws the pictures that explain how the system works (docs/HOW_IT_WORKS.md and the documents that share them).

Standard library only; helpers in svgdraw.py. Numbers in the pictures are the defaults from the code (common.hpp, config.hpp,
signals.cpp). Look at every changed picture in a browser before committing it: the text width is not checked here.

Usage: scripts/gen_concept_images.py    # writes docs/images/how/*.svg
"""

from svgdraw import AMBER, BAD, BLUE, CASE, GOOD, INK, ORANGE, PURPLE, ROOT, SOFT, Svg

LED = {"white": "#f5f5f5", "yellow": "#f2c21b", "green": "#2faa4f", "magenta": "#c23bc2", "cyan": "#1fb5c4", "blue": "#2f7fd6", "red": "#e02f2f"}


def lamp(s, x, y, color, r=11):
    s.add(f'<circle cx="{x}" cy="{y}" r="{r}" fill="{LED[color]}" stroke="{INK}" stroke-width="1.5"/>')


def system(out):
    s = Svg(960, 560, "Z czego składa się GardenControl")
    s.box(30, 40, 230, 90, ["Panel WWW", "telefon albo komputer", "w domowej sieci"])
    s.box(350, 30, 260, 110, ["Sterownik w ogrodzie", "harmonogram, limity,", "zabezpieczenia, historia"], "dark", 16)
    s.box(700, 40, 230, 90, ["Elektrozawory", "do 8 wyjść", "na przekaźnikach"], "water")
    s.path([(260, 85), (341, 85)], INK, 3, both=False)
    s.path([(610, 85), (691, 85)], PURPLE, 4)
    s.rect(20, 210, 920, 240, "#fbfcfd", SOFT, 10, 'stroke-dasharray="7 5"')
    s.text(36, 236, "Opcjonalnie", bold=True, fill=SOFT)
    s.box(40, 260, 220, 80, ["Home Assistant", "stan i przyciski"])
    s.box(370, 260, 220, 80, ["Broker MQTT", "pośrednik wiadomości"])
    s.box(700, 260, 220, 80, ["GardenControl Server", "wiele sterowników"])
    s.box(700, 376, 220, 60, ["GitHub", "wydania firmware"], "white")
    s.path([(480, 149), (480, 251)], BLUE, 3, both=True)
    s.path([(269, 300), (361, 300)], BLUE, 3, both=True)
    s.path([(599, 300), (691, 300)], BLUE, 3, both=True)
    s.path([(810, 260), (810, 180), (560, 180), (560, 149)], GOOD, 3)
    s.path([(810, 376), (810, 349)], SOFT, 3)
    s.text(496, 206, "MQTT", fill=BLUE, bold=True, size=14)
    s.text(690, 170, "REST z tokenem", "middle", GOOD, True, 14)
    s.text(30, 486, "Podlewanie zależy tylko od sterownika. Możesz wyłączyć wszystko w ramce i Internet: harmonogram działa dalej.")
    s.text(30, 510, "Serwer i Home Assistant wysyłają prośby. O tym, czy zawór się otworzy, zawsze decyduje sterownik.")
    s.text(30, 540, "Do działania nie potrzeba chmury ani konta u producenta.", fill=GOOD, bold=True)
    s.save(out / "system.svg")


def modes(out):
    s = Svg(960, 620, "Tryby pracy sterownika")
    s.box(30, 170, 230, 110, ["Rozbrojony", "nic się nie włączy", "tak domyślnie startuje"], "white")
    lamp(s, 52, 192, "yellow")
    rows = (("green", "Automatyczny", "programy startują same według planu", "ręczny start też działa"),
            ("magenta", "Ręczny", "tylko to, co sam uruchomisz:", "sekcja albo program"),
            ("cyan", "Serwis", "krótkie próby sekcji, do 2 minut", "szybki test wszystkich sekcji"))
    for i, (color, name, a, b) in enumerate(rows):
        y = 40 + i * 135
        s.box(560, y, 370, 100, [name, a, b], "white")
        lamp(s, 584, y + 24, color)
        s.path([(260, 225), (410, 225), (410, y + 50), (551, y + 50)] if y + 50 != 225 else [(260, 225), (551, 225)], GOOD, 3)
    s.text(335, 206, "Uzbrój", "middle", GOOD, True)
    s.path([(745, 410), (745, 450), (145, 450), (145, 289)], BAD, 3)
    s.text(440, 440, "STOP albo „Rozbrój” z każdego trybu", "middle", BAD, True)
    s.line([(930, 90), (946, 90), (946, 430), (745, 430)], BAD, 3)
    s.line([(930, 225), (946, 225)], BAD, 3)
    s.dot(946, 225, BAD, 5)
    s.dot(745, 430, BAD, 5)
    s.box(30, 484, 230, 110, ["AWARIA", "wyłącza wszystko, co może,", "start zablokowany"], "bad")
    lamp(s, 52, 506, "red")
    s.path([(100, 484), (100, 289)], SOFT, 3)
    s.lines(290, 494, ["Awaria włącza się sama, np. gdy przekaźnik nie potwierdza stanu.",
                       "Wyjście: usuń przyczynę i potwierdź alarmy. Sterownik wróci do",
                       "trybu rozbrojonego, a uzbroić musisz go sam."])
    s.lines(290, 570, ["Uzbrojenie wymaga: braku awarii i trwającej aktualizacji, zwolnionego STOP",
                       "i potwierdzenia, że wszystkie przekaźniki są wyłączone."], size=14, fill=SOFT)
    s.save(out / "modes.svg")


def schedule(out):
    s = Svg(960, 640, "Co sprawdza sterownik przed startem programu")
    s.box(40, 20, 420, 50, ["Nadeszła godzina startu w dniu podlewania"], "dark")
    steps = (("Czy zegar jest ustawiony?", "Bez pewnego czasu cały plan czeka."),
             ("Czy jest tryb automatyczny?", "W innych trybach plan nie działa."),
             ("Czy czujnik deszczu jest suchy?", "Mokry albo nieczytelny czujnik wstrzymuje start."),
             ("Czy STOP jest zwolniony?", "Wciśnięty albo nieczytelny STOP blokuje start."),
             ("Czy program mieści się w limicie?", "Domyślnie najwyżej 120 minut bez przerwy."))
    y = 70
    for q, why in steps:
        s.path([(250, y), (250, y + 25)], INK, 3)
        s.box(40, y + 34, 420, 46, [q])
        s.path([(460, y + 57), (531, y + 57)], BAD, 3)
        s.text(495, y + 47, "nie", "middle", BAD, True, 14)
        s.text(548, y + 62, why, size=15)
        y += 80
    s.path([(250, y), (250, y + 25)], GOOD, 3)
    s.text(264, y + 20, "tak", fill=GOOD, bold=True, size=14)
    s.box(40, y + 34, 420, 50, ["Program rusza"], "ok")
    s.box(560, y + 28, 360, 62, ["Program pominięty", "wpis z przyczyną w historii"], "bad")
    s.text(40, y + 124, "Pominięty start nie jest nadrabiany, liczy się dopiero następny termin. Bez czujnika deszczu trzecie pytanie odpada.")
    s.save(out / "schedule.svg")


def bar(s, x1, x2, y, color, label="", h=30, ink="#ffffff"):
    s.rect(x1, y, x2 - x1, h, color, color, 4)
    if label:
        s.text((x1 + x2) / 2, y + h / 2 + 5, label, "middle", ink, True, 14)


def timeline(out):
    s = Svg(960, 400, "Przebieg programu z trzema sekcjami")
    rows = ("Zawór główny", "Sekcja 1", "Sekcja 2", "Sekcja 3")
    for i, name in enumerate(rows):
        y = 50 + i * 52
        s.text(40, y + 21, name, bold=True)
        s.line([(180, y + 15), (920, y + 15)], "#d5dee5", 2)
    bar(s, 200, 890, 50, PURPLE, "otwarty przez cały program (jeśli go używasz)")
    for i, (a, b) in enumerate(((230, 420), (450, 630), (660, 860))):
        bar(s, a, b, 102 + i * 52, BLUE, "10 min")
    for a in (200, 230, 420, 450, 630, 660, 860, 890):
        s.line([(a, 36), (a, 262)], SOFT, 1, "3 4")
    for x, label in ((215, "1 s"), (435, "2 s"), (645, "2 s"), (875, "1 s")):
        s.text(x, 280, label, "middle", bold=True, size=14)
    s.text(215, 298, "główny wcześniej", "middle", size=13)
    s.text(435, 298, "przerwa", "middle", size=13)
    s.text(645, 298, "przerwa", "middle", size=13)
    s.text(870, 298, "główny później", "middle", size=13)
    s.text(40, 336, "Zawsze działa najwyżej jedna sekcja. Następna otwiera się dopiero po potwierdzeniu, że poprzednia jest wyłączona.")
    s.text(40, 360, "Program podlewa sekcje po kolei. Czasy sekcji ustawiasz w programie, przerwy w konfiguracji.")
    s.text(40, 386, "Rysunek nie zachowuje skali: przerwy są w sekundach, podlewanie w minutach.", fill=SOFT, size=14)
    s.save(out / "timeline.svg")


def cycle_soak(out):
    s = Svg(960, 470, "Cycle & Soak: podlewanie w cyklach")
    x0, k = 60, 13.0
    s.text(40, 32, "Przykład: dwie sekcje po 20 minut, cykl 10 minut, wsiąkanie 10 minut", bold=True, size=16)
    rows = (("Bez cykli: woda może spływać, zanim wsiąknie", ((1, 0, 20), (2, 20, 40))),
            ("Z cyklami, bez przeplatania", ((1, 0, 10), (0, 10, 20), (1, 20, 30), (2, 30, 40), (0, 40, 50), (2, 50, 60))),
            ("Z cyklami i przeplataniem: druga sekcja podlewa, gdy pierwsza wsiąka", ((1, 0, 10), (2, 10, 20), (1, 20, 30), (2, 30, 40))))
    for i, (title, parts) in enumerate(rows):
        y = 64 + i * 92
        s.text(40, y + 12, title)
        for zone, a, b in parts:
            xa, xb = x0 + a * k, x0 + b * k
            if zone:
                bar(s, xa + 1, xb - 1, y + 24, BLUE if zone == 1 else GOOD, f"Sekcja {zone}")
            else:
                s.rect(xa + 1, y + 24, xb - xa - 2, 30, "#ffffff", SOFT, 4, 'stroke-dasharray="5 4"')
                s.text((xa + xb) / 2, y + 44, "wsiąkanie", "middle", SOFT, size=14)
        end = parts[-1][2]
        s.text(x0 + end * k + 12, y + 44, f"{end} min", bold=True)
    y = 340
    s.line([(x0, y), (x0 + 60 * k, y)], INK, 2)
    for m in range(0, 61, 10):
        s.line([(x0 + m * k, y - 5), (x0 + m * k, y + 5)], INK, 2)
        s.text(x0 + m * k, y + 24, f"{m} min", "middle", size=13)
    s.text(40, 398, "Każda sekcja dostaje tyle samo wody. Cykl i wsiąkanie ustawiasz osobno dla każdej sekcji.")
    s.text(40, 422, "Podczas samego wsiąkania wszystkie zawory są zamknięte, także główny.")
    s.text(40, 450, "Pominięto dwusekundowe przerwy między sekcjami.", fill=SOFT, size=14)
    s.save(out / "cycle-soak.svg")


def adjustment(out):
    s = Svg(960, 300, "Jak liczy się czas podlewania sekcji w programie")
    s.text(40, 34, "Przykład: 20 minut w programie, lipiec", bold=True, size=16)
    blocks = (("Program", "20 min", "plain"), ("Cały ogród", "90%", "ok"), ("Miesiąc", "120%", "ok"), ("Sekcja", "75%", "ok"), ("Wynik", "16 min 12 s", "dark"))
    x = 40
    for i, (name, value, kind) in enumerate(blocks):
        s.rect(x, 60, 144, 84, {"plain": "#e3edf5", "ok": "#e6f3ea", "dark": CASE}[kind], {"plain": SOFT, "ok": GOOD, "dark": CASE}[kind])
        ink = "#ffffff" if kind == "dark" else INK
        s.text(x + 72, 92, name, "middle", ink, size=14)
        s.text(x + 72, 122, value, "middle", ink, True, 18)
        if i < 4:
            s.text(x + 164, 110, "=" if i == 3 else "×", "middle", bold=True, size=22)
        x += 184
    s.text(40, 186, "Korekty mnożą się przez siebie. Miesięczna działa tylko po włączeniu, sekcja z wynikiem 0 jest pomijana.")
    s.text(40, 210, "Wynik nigdy nie przekroczy maksymalnego czasu sekcji (domyślnie 30 minut).")
    s.text(40, 234, "Korekty dotyczą programów. Sekcja włączona ręcznie podlewa dokładnie tyle, ile ustawisz.")
    s.text(40, 268, "Zmieniasz jedną liczbę zamiast wszystkich programów, np. 120% w upały.", fill=GOOD, bold=True)
    s.save(out / "adjustment.svg")


def interruptions(out):
    s = Svg(960, 610, "Co się dzieje, gdy coś przerwie podlewanie")
    cols = ((30, 250), (290, 310), (610, 320))
    for (x, _), head in zip(cols, ("Zdarzenie", "Trwające podlewanie", "Co dalej"), strict=True):
        s.text(x + 14, 34, head, bold=True, fill=SOFT)
    rows = (("bad", "STOP", "przycisk, panel, serwer, HA", "kończy się od razu,", "kolejka znika", "sterownik rozbrojony,", "uzbrajasz go sam"),
            ("warn", "Deszcz przez 60 s", "czujnik deszczu", "program z planu kończy się,", "ręczne trwa dalej", "tryb bez zmian, następny", "start według planu"),
            ("bad", "Awaria wyjścia", "brak potwierdzenia przekaźnika", "sterownik wyłącza wszystko,", "co może wyłączyć", "tryb AWARIA do usunięcia", "przyczyny i potwierdzenia"),
            ("warn", "Zanik zasilania", "prąd albo zasilacz", "zawory zamykają się", "bez prądu (typ NC)", "start rozbrojony, opcjonalnie", "wraca i dokańcza"),
            ("ok", "Brak sieci", "LAN, Wi-Fi, serwer, MQTT, HA", "trwa bez zmian", "", "harmonogram działa dalej", ""),
            ("ok", "Brak pewnego czasu", "po długim braku zasilania", "trwa do końca", "", "starty z planu czekają", "na ustawienie zegara"))
    for i, (kind, name, sub, a1, a2, b1, b2) in enumerate(rows):
        y = 50 + i * 82
        s.box(cols[0][0], y, 250, 68, [name, sub], kind, 14)
        for (x, w), one, two in ((cols[1], a1, a2), (cols[2], b1, b2)):
            s.rect(x, y, w, 68, "#f8fafc", "#d5dee5")
            s.lines(x + 14, y + (30 if two else 40), [r for r in (one, two) if r])
    s.text(30, 572, "Dokończenie po zaniku zasilania jest domyślnie wyłączone. Działa tylko, gdy przerwa była krótka (60 minut)")
    s.text(30, 594, "i sterownik zna czas. Po STOP nic nie jest wznawiane.")
    s.save(out / "interruptions.svg")


def safety(out):
    s = Svg(960, 560, "Warstwy zabezpieczeń")
    rows = (("ok", "1. Reguły podlewania", "jedna sekcja naraz, 30 min na sekcję, 120 min pracy bez przerwy", "Chroni przed: pomyłką w programie, zapomnianą sekcją"),
            ("ok", "2. Nadzór przekaźników", "odczyt po każdym zapisie, alarm i AWARIA przy niezgodności", "Chroni przed: błędem elektroniki, który da się wykryć"),
            ("ok", "3. STOP i rozbrojenie", "przycisk, panel, serwer; po restarcie domyślnie rozbrojony", "Chroni przed: niechcianym startem, pozwala przerwać"),
            ("bad", "4. Wyłącznik zasilania zaworów", "osobny element instalacji, musisz dodać go sam", "Chroni przed: sklejonym stykiem i zawieszoną płytką"))
    for i, (kind, name, what, why) in enumerate(rows):
        y = 24 + i * 84
        s.rect(30, y, 900, 72, {"ok": "#e6f3ea", "bad": "#f8e3e3"}[kind], {"ok": GOOD, "bad": BAD}[kind])
        s.text(50, y + 29, name, bold=True, size=16)
        s.text(50, y + 54, why, size=14, fill="#475a67")
        s.text(912, y + 29, what, "end", size=14)
    s.text(30, 390, "Dlaczego warstwa 4 jest obowiązkowa. Program nie wyłączy przekaźnika, gdy:", bold=True, fill=BAD)
    s.lines(48, 416, ["• styk przekaźnika się sklei,", "• płytka jest w trybie wgrywania firmware (przyciski BOOT i RESET albo komputer przez USB),",
                      "• zawiedzie magistrala między procesorem a przekaźnikami; przekaźnik trzyma wtedy ostatni stan."], step=24)
    s.text(30, 496, "Po krótkim spadku napięcia przekaźnik, który pracował, może też na chwilę włączyć się sam.")
    s.text(30, 530, "Dwa ostatnie punkty listy i impuls po spadku napięcia potwierdzono na płytce, bez zaworów.", fill=AMBER, bold=True, size=14)
    s.save(out / "safety.svg")


def signals(out):
    s = Svg(960, 736, "Dioda i brzęczyk na płytce")
    s.text(30, 32, "Dioda", bold=True, size=18)
    s.text(420, 32, "4 sekundy", "middle", SOFT, size=13)
    s.text(560, 32, "Znaczenie", bold=True, fill=SOFT)
    slow, fast = [(0, 1), (2, 3)], [(i * 0.5, i * 0.5 + 0.25) for i in range(8)]
    rows = (("white", "biała", [(0, 4)], "sterownik się uruchamia"), ("yellow", "żółta", [(0, 4)], "rozbrojony, nic się nie włączy"), ("green", "zielona", [(0, 4)], "automat czeka na następny start"),
            ("magenta", "fioletowa", [(0, 4)], "tryb ręczny, nic nie pracuje"), ("cyan", "turkusowa", [(0, 4)], "tryb serwisowy, nic nie pracuje"),
            ("blue", "niebieska", [(0, 4)], "trwa podlewanie albo wsiąkanie"), ("red", "czerwona, miga wolno", slow, "ostrzeżenie do potwierdzenia"),
            ("red", "czerwona, miga szybko", fast, "awaria albo alarm krytyczny"), ("red", "czerwona przez 2 s", [(0, 2)], "przyjęto STOP"),
            ("green", "zielona, miga przez 2 s", fast[:4], "uzbrojono przyciskiem"), ("red", "czerwona, miga przez 2 s", fast[:4], "przycisk: odmowa uzbrojenia"))
    for i, (color, name, on, text) in enumerate(rows):
        y = 48 + i * 36
        lamp(s, 44, y + 13, color)
        s.text(66, y + 18, name)
        s.rect(310, y + 2, 220, 22, "#dfe5ea", "#dfe5ea", 3)
        for a, b in on:
            s.rect(310 + a * 55, y + 2, (b - a) * 55, 22, LED[color], SOFT if color == "white" else LED[color], 2)
        s.text(560, y + 18, text)
    s.text(30, 486, "Brzęczyk", bold=True, size=18)
    s.text(420, 486, "1 sekunda", "middle", SOFT, size=13)
    s.text(560, 486, "Znaczenie", bold=True, fill=SOFT)
    tones = (("jeden długi", (400,), "przyjęto STOP"), ("krótki i długi", (100, 100, 400), "uzbrojono przyciskiem"),
             ("dwa długie", (400, 200, 400), "przycisk: odmowa uzbrojenia"), ("trzy krótkie", (150, 120, 150, 120, 150), "alarm krytyczny, co 10 min do potwierdzenia"))
    for i, (name, seq, text) in enumerate(tones):
        y = 502 + i * 36
        s.text(66, y + 18, name)
        s.rect(310, y + 2, 220, 22, "#dfe5ea", "#dfe5ea", 3)
        x = 310.0
        for j, ms in enumerate(seq):
            if j % 2 == 0:
                s.rect(round(x, 1), y + 2, round(ms * 0.22, 1), 22, INK, INK, 2)
            x += ms * 0.22
        s.text(560, y + 18, text)
    s.text(30, 672, "Dźwięki startu i końca podlewania są domyślnie wyłączone. Cisza nocna (22:00–7:00) przyciemnia diodę i wycisza")
    s.text(30, 694, "alarmy, ale nie potwierdzenie STOP i uzbrojenia. Jasność, dźwięki i ciszę ustawisz w panelu.")
    s.text(30, 724, "Dioda pokazuje, co wie sterownik. Nie jest dowodem, że woda nie płynie.", fill=BAD, bold=True)
    s.save(out / "signals.svg")


def update(out):
    s = Svg(960, 500, "Aktualizacja firmware")
    s.box(30, 40, 190, 90, ["1. Rozbrój", "wszystkie sekcje", "zamknięte"])
    s.box(265, 40, 190, 90, ["2. Wyślij plik", "z panelu albo", "z serwera"])
    s.box(500, 40, 200, 90, ["3. Kontrola", "rodzaj obrazu,", "suma SHA-256"])
    s.box(745, 40, 185, 90, ["4. Restart", "nowa wersja", "na próbę"])
    for a, b in ((220, 256), (455, 491), (700, 736)):
        s.path([(a, 85), (b, 85)], INK, 3)
    s.path([(600, 130), (600, 201)], BAD, 3)
    s.text(612, 164, "błąd", fill=BAD, bold=True, size=14)
    s.box(500, 210, 200, 70, ["Plik odrzucony", "stara wersja działa"], "bad")
    s.path([(838, 130), (838, 201)], INK, 3)
    s.box(745, 210, 185, 90, ["5. Próba", "czy wszystko", "działa?"], "warn")
    s.path([(780, 300), (780, 340), (260, 340), (260, 361)], GOOD, 3)
    s.text(500, 332, "60 sekund poprawnej pracy", "middle", GOOD, True, 14)
    s.path([(890, 300), (890, 340), (815, 340), (815, 361)], BAD, 3)
    s.box(60, 370, 400, 66, ["Nowa wersja zatwierdzona", "ustawienia zostają, sterownik czeka rozbrojony"], "ok", 14)
    s.box(560, 370, 370, 66, ["Powrót do poprzedniej wersji", "błąd, restart albo zanik zasilania w próbie"], "bad", 14)
    s.text(30, 466, "Po aktualizacji uzbrój sterownik ponownie. Serwer wysyła tylko pliki z wydań GitHub o zgodnej sumie.")
    s.text(30, 490, "Pliki nie mają podpisu: hasła do panelu i tokenu z prawem aktualizacji strzeż jak klucza.", fill=BAD, bold=True, size=14)
    s.save(out / "update.svg")


def command(out):
    s = Svg(960, 560, "Droga polecenia z serwera do sterownika")
    xs = (110, 390, 700)
    for x, name, sub in zip(xs, ("Przeglądarka", "GardenControl Server", "Sterownik"), ("Ty", "zapisuje w dzienniku", "sprawdza i decyduje"), strict=True):
        s.box(x - 100, 20, 200, 56, [name, sub], "dark" if name == "Sterownik" else "plain", 14)
        s.line([(x, 76), (x, 330)], SOFT, 2, "5 5")
    for y, a, b, label, color in ((120, 0, 1, "Start sekcji 1 na 10 min", INK), (165, 1, 2, "polecenie z numerem i godziną", BLUE),
                                  (255, 2, 1, "wynik: przyjęte albo powód odmowy", BLUE), (300, 1, 0, "pokazuje wynik", INK)):
        d = 9 if b > a else -9
        s.path([(xs[a], y), (xs[b] - d, y)], color, 3)
        s.text((xs[a] + xs[b]) / 2, y - 9, label, "middle", color, True, 14)
    s.lines(716, 200, ["tryb, STOP, limity,", "czy polecenie świeże", "i czy się nie powtarza"], step=19, size=14)
    s.text(30, 366, "Możliwe wyniki", bold=True)
    for i, (kind, name, a, b) in enumerate((("ok", "Przyjęte", "sterownik potwierdził", ""), ("bad", "Odrzucone", "serwer pokazuje powód,", "np. rozbrojony"),
                                            ("warn", "Bez potwierdzenia", "sprawdź stan na ekranie;", "serwer nie ponawia"), ("bad", "Sterownik offline", "nic nie wysłano,", "nic nie czeka"))):
        s.box(30 + i * 228, 382, 214, 82, [name, a] + ([b] if b else []), kind, 14)
    s.text(30, 498, "Start nigdy nie jest powtarzany, bo druga kopia mogłaby podlać dwa razy. Polecenie starsze niż 30 s przepada.")
    s.text(30, 522, "Polecenia idą przez MQTT, a gdy broker nie działa, przez REST.")
    s.text(30, 548, "STOP jest wyjątkiem: idzie obiema drogami naraz i zawsze jest wykonywany.", fill=BAD, bold=True)
    s.save(out / "command.svg")


def config_sync(out):
    s = Svg(960, 470, "Zmiana ustawień z serwera")
    s.box(30, 40, 200, 90, ["1. Projekt", "zmieniasz ustawienia", "na serwerze"])
    s.box(290, 40, 200, 90, ["2. Zastosuj", "z numerem wersji,", "od której zacząłeś"])
    s.box(550, 40, 380, 90, ["3. Sterownik porównuje numer", "czy ktoś nie zmienił ustawień", "w międzyczasie?"], "dark")
    s.path([(230, 85), (281, 85)], INK, 3)
    s.path([(490, 85), (541, 85)], INK, 3)
    s.path([(640, 130), (640, 170), (170, 170), (170, 211)], GOOD, 3)
    s.path([(740, 130), (740, 190), (480, 190), (480, 211)], ORANGE, 3)
    s.path([(850, 130), (850, 190), (800, 190), (800, 211)], BAD, 3)
    s.box(30, 220, 280, 84, ["Zapisane", "sterownik ma nowe", "ustawienia i numer"], "ok")
    s.box(340, 220, 280, 84, ["Trwa podlewanie", "serwer spróbuje sam,", "gdy sterownik skończy"], "warn")
    s.box(650, 220, 280, 84, ["Konflikt", "serwer pokazuje różnice,", "decydujesz Ty"], "bad")
    s.text(30, 346, "Niczyja zmiana nie znika po cichu: serwer nigdy sam nie nadpisze ustawień zmienionych w panelu sterownika.")
    s.text(30, 378, "Tylko w panelu sterownika zmienisz:", bold=True)
    s.lines(30, 402, ["wejścia (STOP, deszcz, uzbrojenie), zawór główny, limity, sieć, MQTT, zachowanie po deszczu", "i zaniku zasilania, moduły RS485 i przepływomierz."])
    s.text(30, 454, "Dzięki temu serwer nie może wyłączyć przycisku STOP ani podnieść limitów.", fill=GOOD, bold=True)
    s.save(out / "config-sync.svg")


def mqtt(out):
    s = Svg(960, 500, "Co płynie przez MQTT")
    s.box(30, 130, 210, 130, ["Sterownik", "publikuje stan,", "słucha poleceń"], "dark")
    s.box(395, 130, 170, 130, ["Broker MQTT", "Twój, w domowej", "sieci"])
    s.box(720, 60, 210, 90, ["Home Assistant", "encje tworzą się same"])
    s.box(720, 240, 210, 90, ["GardenControl Server", "historia i wykresy"])
    s.path([(240, 165), (386, 165)], BLUE, 3)
    s.path([(395, 225), (249, 225)], ORANGE, 3)
    s.text(316, 153, "stan", "middle", BLUE, True, 14)
    s.text(316, 248, "polecenia", "middle", ORANGE, True, 14)
    s.path([(565, 165), (640, 165), (640, 90), (711, 90)], BLUE, 3)
    s.path([(720, 125), (670, 125), (670, 205), (574, 205)], ORANGE, 3)
    s.path([(565, 185), (610, 185), (610, 270), (711, 270)], BLUE, 3)
    s.path([(720, 305), (590, 305), (590, 235), (574, 235)], ORANGE, 3)
    s.text(30, 370, "Stan", bold=True, fill=BLUE)
    s.lines(30, 393, ["tryb, sekcja i pozostały czas, następny start,", "deszcz, czujniki, przepływ, alarmy, online i offline"], size=14)
    s.text(500, 370, "Polecenia", bold=True, fill=ORANGE)
    s.lines(500, 393, ["STOP, start i stop sekcji lub programu, czas", "ręczny, rozbrojenie, potwierdzenie alarmów"], size=14)
    s.text(30, 446, "Uzbrojenie przez MQTT jest domyślnie zablokowane; włącza się je w panelu sterownika.")
    s.text(30, 476, "Sterownik odrzuca polecenia zachowane w brokerze (retained), dlatego restart brokera nie uruchomi podlewania.",
           fill=GOOD, bold=True, size=14)
    s.save(out / "mqtt.svg")


def first_start(out):
    s = Svg(960, 560, "Od nowej płytki do pierwszego podlewania")
    steps = (("1. Sama płytka", "bez zaworów i zasilacza,", "tylko kabel USB", "plain"), ("2. Kopia fabryczna", "zapis oryginalnego", "programu płytki", "plain"),
             ("3. Obraz testowy", "próba przekaźników,", "wejść i kabla LAN", "plain"), ("4. Obraz sterownika", "hasło kodem z konsoli,", "potem panel WWW", "plain"),
             ("5. Zasilacz", "najpierw odłącz USB,", "potem podłącz 12–24 V DC", "plain"), ("6. Ustawienia", "sekcje, limity, wejścia,", "przycisk STOP", "plain"),
             ("7. Próba na sucho", "programy klikają", "przekaźnikami, bez wody", "plain"), ("8. Jedna sekcja z wodą", "stoisz obok zaworu", "i wyłącznika", "warn"))
    for i, (name, a, b, kind) in enumerate(steps):
        row, col = divmod(i, 4)
        x, y = 30 + col * 232, 30 + row * 190
        s.box(x, y, 204, 96, [name, a, b], kind, 14)
        if col < 3:
            s.path([(x + 204, y + 48), (x + 223, y + 48)], INK, 3)
    s.path([(828, 126), (828, 174), (132, 174), (132, 211)], INK, 3)
    s.rect(706, 200, 244, 136, "none", BAD, 10, 'stroke-width="2" stroke-dasharray="7 5"')
    s.text(828, 192, "zawory dopiero tutaj", "middle", BAD, True, 14)
    s.text(30, 374, "Przed krokiem 8 musi być gotowe:", bold=True)
    s.lines(48, 400, ["• osobny wyłącznik zasilania zaworów, sprawdzony,", "• instalacja 24 V AC z bezpiecznikiem; część 230 V wykonana przez elektryka,",
                      "• działający przycisk STOP."], step=24)
    s.text(30, 490, "Harmonogram automatyczny włącz na końcu, gdy każda sekcja przeszła próbę z osobna.")
    s.text(30, 516, "Przed każdym późniejszym podłączeniem USB: STOP, a potem wyłącznik zaworów.", fill=BAD, bold=True)
    s.text(30, 544, "Stan projektu: kroki 1–7 wykonano na płytce, próba z wodą jeszcze się nie odbyła.", fill=AMBER, bold=True)
    s.save(out / "first-start.svg")


def add_controller(out):
    s = Svg(960, 330, "Dodanie sterownika do serwera")
    s.rect(20, 20, 300, 200, "#f8fafc", SOFT, 10)
    s.text(36, 46, "Panel sterownika", bold=True, fill=SOFT)
    s.box(40, 62, 260, 62, ["1. Utwórz token API", "System → Tokeny API"])
    s.box(40, 142, 260, 62, ["2. Skopiuj token", "widać go tylko raz"], "warn")
    s.path([(170, 124), (170, 133)], INK, 3)
    s.path([(320, 120), (371, 120)], INK, 3)
    s.rect(380, 20, 560, 200, "#f8fafc", SOFT, 10)
    s.text(396, 46, "GardenControl Server", bold=True, fill=SOFT)
    s.box(400, 62, 250, 62, ["3. Sterowniki → Wykryte", "z MQTT pojawia się sam"])
    s.box(400, 142, 250, 62, ["4. Adres i token", "http://adres-sterownika"])
    s.path([(525, 124), (525, 133)], INK, 3)
    s.path([(650, 173), (691, 173)], INK, 3)
    s.box(700, 122, 220, 82, ["5. Gotowe", "serwer sprawdza, czy", "to ten sterownik"], "ok")
    s.text(30, 256, "Bez MQTT pomiń krok 3 i wpisz identyfikator sterownika ręcznie (gc-…).")
    s.text(30, 280, "Aktualizacje z serwera wymagają tokenu z zaznaczoną zgodą na firmware. Zgody nie da się dodać później.")
    s.text(30, 310, "Zmiana hasła w panelu sterownika unieważnia tokeny: utwórz nowy i dodaj sterownik ponownie.", fill=AMBER, bold=True)
    s.save(out / "add-controller.svg")


def phases(out):
    s = Svg(960, 440, "Fazy pracy silnika podlewania")
    s.box(40, 80, 160, 64, ["idle", "bezczynny"], "white")
    s.box(290, 80, 160, 64, ["preopen", "otwarty główny"])
    s.box(540, 80, 160, 64, ["watering", "sekcja otwarta"], "water")
    s.box(780, 80, 150, 64, ["gap", "przerwa"])
    s.box(540, 230, 160, 64, ["postclose", "zamyka się główny"], "plain", 14)
    s.box(40, 230, 160, 64, ["soak", "wsiąkanie"], "water")
    s.path([(200, 112), (281, 112)], INK, 3)
    s.path([(450, 112), (531, 112)], INK, 3)
    s.path([(700, 102), (771, 102)], GOOD, 3)
    s.path([(855, 80), (855, 46), (620, 46), (620, 71)], GOOD, 3)
    s.text(738, 38, "następna sekcja", "middle", GOOD, True, 14)
    s.path([(620, 144), (620, 221)], INK, 3)
    s.lines(634, 178, ["nic więcej nie", "może ruszyć"], step=18, size=14)
    s.path([(540, 262), (240, 262), (240, 134), (209, 134)], INK, 3)
    s.path([(80, 144), (80, 221)], BLUE, 3)
    s.path([(150, 230), (150, 153)], BLUE, 3)
    s.text(260, 292, "koniec okresu pracy", size=14)
    s.text(40, 336, "Do soak sterownik wchodzi z idle, gdy w kolejce są tylko cykle, które muszą jeszcze wsiąkać (Cycle & Soak).")
    s.text(40, 360, "Bez zaworu głównego fazy preopen i postclose są pomijane.")
    s.text(40, 392, "STOP, rozbrojenie i awaria działają z każdej fazy: zamykają wyjścia i czyszczą kolejkę.", fill=BAD, bold=True)
    s.text(40, 420, "Nazwy faz są takie same w polu phase w REST i MQTT.", fill=SOFT, size=14)
    s.save(out / "phases.svg")


def release(out):
    s = Svg(960, 400, "Droga wydania")
    s.text(30, 32, "Firmware sterownika", bold=True, size=16)
    s.text(30, 232, "Serwer", bold=True, size=16)
    top = (("PR i testy", "ci-ok", "plain"), ("Tag vX.Y.Z", "build i atestacje", "plain"), ("Pre-release", "przed testami płytki", "warn"), ("Testy na płytce", "raport HIL", "bad"), ("Stabilne", "Promote, Latest", "ok"))
    low = (("PR i testy", "ci-ok", "plain"), ("Tag server-vX.Y.Z", "testy E2E", "plain"), ("Obraz w GHCR", "skan podatności", "plain"), ("Wydanie serwera", "bez bramki HIL", "ok"))
    for y, row in ((50, top), (250, low)):
        for i, (name, sub, kind) in enumerate(row):
            x = 30 + i * 184
            s.box(x, y, 160, 70, [name, sub], kind, 13)
            if i < len(row) - 1:
                s.path([(x + 160, y + 35), (x + 175, y + 35)], INK, 3)
    s.path([(662, 120), (662, 160), (110, 160), (110, 129)], BAD, 3)
    s.text(386, 152, "błąd na płytce: poprawka i nowa wersja", "middle", BAD, True, 14)
    s.text(30, 190, "Pre-release ma oznaczenie UNVERIFIED_HARDWARE. Wydanie stabilne wymaga zaliczonego raportu HIL.")
    s.text(30, 360, "Obie części mają osobne wersje i wydania. Zgodność zapewnia wersja protokołu (proto), nie numer wydania.")
    s.save(out / "release.svg")


if __name__ == "__main__":
    folder = ROOT / "docs" / "images" / "how"
    for draw in (system, modes, schedule, timeline, cycle_soak, adjustment, interruptions, safety, signals, update, command, config_sync,
                 mqtt, first_start, add_controller, phases, release):
        draw(folder)
