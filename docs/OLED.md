# Wyświetlacz OLED przy sterowniku

Mały ekran 128×64 obok sterownika pokazuje podlewanie, alarmy, najbliższy start i czujniki, bez telefonu i komputera.
Dostępny od firmware 0.6.0, domyślnie wyłączony.

![Przykładowe ekrany: podlewanie, alarm, następny start, czujnik z wykresem, zegar, informacje](images/oled/overview.png)

> **Stan (2026-12-27):** w wydaniu stabilnym 0.6.0. Na płytce z modułem 1,3″ (SH1106) i firmware 0.6.0-rc.11 działał ponad dobę bez błędów. Test HIL-39 zamknięty
> decyzją właściciela; zwarć na przewodzie nie sprawdzono ([wyniki](HARDWARE_VALIDATION.md)).

- **Tylko pokazuje stan** i niczym nie steruje. Awaria lub odłączenie wyświetlacza nie wpływa na podlewanie, STOP ani harmonogram.
- Ma osobną magistralę I2C, niezależną od przekaźników (ADR-061 w [DECISIONS.md](DECISIONS.md)).
- Teksty są po polsku albo po angielsku, zgodnie z językiem ustawionym w sterowniku.

Obrazy ekranów na tej stronie (poza zdjęciem obudowy) narysował kod firmware na przykładowych danych, więc są zgodne z wyświetlaczem co do piksela. Kolor zależy
od modułu.

## Co jest potrzebne
| Element | Uwagi |
|---|---|
| Moduł OLED 128×64, I2C, 4 piny | układ **SH1106** (zwykle 1,3″), sprawdzony na płytce, albo SSD1306 (zwykle 0,96″), jeszcze niesprawdzony |
| 4 krótkie przewody | żeńskie końcówki na listwę płytki i moduł |
| Obudowa (opcjonalnie) | plik STL w tym repozytorium, patrz [Obudowa](#obudowa-na-szynę-din) |
| Bezpiecznik polimerowy (zalecany) | w szereg z VCC; zwarcie w kablu może inaczej zresetować sterownik |

## Podłączenie
Pozostałe elementy instalacji: [WIRING.md](WIRING.md).

**Wyłącz całe zasilanie sterownika, także USB.** Potem połącz cztery przewody:

![Schemat: SCK do pinu 2, SDA do pinu 1, GND do G, VCC do 3V3](images/oled/wiring.svg)

| Moduł | Napis na listwie płytki | Pin od lewej (złącza śrubowe u góry) |
|---|---|---|
| SCK (SCL) | **2** (GPIO2) | 2 |
| SDA | **1** (GPIO1) | 3 |
| GND | **G** | 5 |
| VCC | **3V3** | 6 |

- **Nie używaj pinów opisanych SDA i SCL.** Należą do magistrali przekaźników, a jej błąd zatrzymuje podlewanie.
- **Nie podłączaj do 5V.** Rząd dalszy od złączy śrubowych ma na końcu dwa takie piny.
- **Sprawdź opis przy złączu modułu.** W różnych modułach VCC i GND bywają zamienione. Od strony pinów kolejność jest odwrotna niż od przodu.
- Napisy na płytce są lekko przesunięte względem pinów, dlatego policz piny. Z multimetrem: przed podłączeniem SDA i SCK zmierz na module
  3,3 V z plusem na VCC.

Szczegóły elektryczne: [HARDWARE.md](HARDWARE.md).

## Włączenie
1. W panelu sterownika otwórz **Konfiguracja → Wyświetlacz** i zaznacz „Włącz wyświetlacz”.
2. Wybierz **układ** zgodny z modułem, adres zostaw na „wykryj”, kliknij „Zapisz”.
3. Kliknij **„Obraz testowy”**. Przez 10 s ma być widoczna ramka przy wszystkich czterech krawędziach.

<img src="images/oled/test.png" alt="Obraz testowy z ramką" width="280">

„Podgląd na żywo” w panelu pokazuje to samo co wyświetlacz, także gdy moduł nie odpowiada.

<img src="images/oled/panel.png" alt="Ustawienia wyświetlacza w panelu sterownika (symulator)" width="720">

## Ekrany przy zdarzeniach
Pojawiają się same, przed ekranami spoczynkowymi.

| | | |
|---|---|---|
| <img src="images/oled/watering.png" alt="Podlewanie, duży czas" width="270"><br>**Podlewanie, duży czas:** sekcja, pozostały czas, postęp, następna sekcja i numer w programie | <img src="images/oled/queue.png" alt="Podlewanie, lista kolejki" width="270"><br>**Podlewanie, lista kolejki:** bieżąca sekcja i trzy następne | <img src="images/oled/soak.png" alt="Wsiąkanie" width="270"><br>**Wsiąkanie:** przerwa Cycle & Soak, czas do kolejnego cyklu |
| <img src="images/oled/rain.png" alt="Deszcz" width="270"><br>**Deszcz:** odliczanie do przerwania programu z harmonogramu | <img src="images/oled/alarm.png" alt="Alarm" width="270"><br>**Alarm:** treść i szczegóły, przy kilku alarmach po kolei | <img src="images/oled/disarmed.png" alt="Rozbrojony" width="270"><br>**Rozbrojony:** harmonogram nie podlewa |

- Podlewanie: do wyboru „duży czas”, „lista kolejki” albo „na zmianę”.
- Wsiąkanie, deszcz i „Rozbrojony” można wyłączyć. **Alarmu nie można.**
- Alarm krytyczny zajmuje cały ekran, dopóki go nie potwierdzisz. Ekran z alarmem też gaśnie po ustawionym czasie. Trwające ostrzeżenie pokazuje się na zmianę z innymi ekranami, więc nie
  zasłania podlewania.
- „Rozbrojony” pokazuje się po kolei razem z ekranami w spoczynku.

## Ekrany w spoczynku
Zaznaczone zmieniają się po kolei, domyślnie co 8 s. Kolejność ustawiasz strzałkami w panelu.

| Domyślnie włączone | | |
|---|---|---|
| <img src="images/oled/next.png" alt="Następny start" width="270"><br>**Następny start:** program, dzień, godzina i czas do startu | <img src="images/oled/sensor.png" alt="Czujnik z wykresem" width="270"><br>**Czujnik z wykresem:** bieżąca wartość, najwyższa i najniższa na wykresie, około 4 h | <img src="images/oled/upcoming.png" alt="Najbliższe starty" width="270"><br>**Najbliższe starty:** do czterech programów |
| <img src="images/oled/clock.png" alt="Duży zegar" width="270"><br>**Duży zegar** z datą | <img src="images/oled/info.png" alt="Informacje" width="270"><br>**Informacje:** adres IP, MQTT, czas pracy, wersja | |

| Do włączenia | | |
|---|---|---|
| <img src="images/oled/sensors.png" alt="Wszystkie czujniki" width="270"><br>**Wszystkie czujniki:** do czterech | <img src="images/oled/zones.png" alt="Sekcje" width="270"><br>**Sekcje 1–8:** numer bez ramki to sekcja wyłączona | <img src="images/oled/last.png" alt="Ostatnie podlewanie" width="270"><br>**Ostatnie podlewanie:** kiedy, jak się skończyło, ile sekcji |
| <img src="images/oled/inputs.png" alt="Wejścia" width="270"><br>**Wejścia** z przypisaną funkcją: deszcz, STOP, uzbrojenie | <img src="images/oled/adjust.png" alt="Korekta podlewania" width="270"><br>**Korekta podlewania:** globalna i miesięczna razem | |

- **Ekran bez danych jest pomijany:** czujniki, gdy żadnego nie ma; „Najbliższe starty” przy mniej niż dwóch; zegar bez ustawionego czasu;
  „Ostatnie podlewanie” do pierwszego podlewania po starcie sterownika.
- Wykres i ostatnie podlewanie są tylko w pamięci RAM: po restarcie zaczynają się od nowa.
- Za długie nazwy są obcinane.

## Jasność i wygaszanie
| Ustawienie | Domyślnie | Działanie |
|---|---|---|
| Jasność | 60 % | w dzień |
| Jasność nocna | 5 % | w godzinach ciszy nocnej ustawionych w Sygnalizacji, gdy przyciemnianie jest włączone |
| Zmiana ekranu co | 8 s | od 3 do 60 s |
| Wygaś po | 5 min | od 0 do 240 min; 0 = nigdy. Wygaszanie chroni OLED przed wypaleniem |
| Obróć obraz o 180° | nie | gdy moduł jest zamontowany do góry nogami |

W czasie podlewania i wsiąkania ekran nie gaśnie. Wygaszony budzą: nowy alarm, start podlewania, zmiana trybu, przyciski „Następny ekran”
i „Obraz testowy” w panelu oraz **krótkie wciśnięcie przycisku uzbrojenia**. Krótkie wciśnięcie nie uzbraja, do tego trzeba przytrzymać
przycisk co najmniej 1 s.

## Gdy coś nie działa
| Objaw | Co zrobić |
|---|---|
| Ekran ciemny, w panelu „wyłączony” | zaznacz „Włącz wyświetlacz” i zapisz |
| Ekran ciemny, w panelu „działa” | mógł zostać wygaszony: „Następny ekran” go budzi |
| W panelu „nie odpowiada” | wyłącz zasilanie, sprawdź VCC, GND, SDA i SCK. Sterownik ponawia próbę co 30 s |
| Obraz przesunięty, ucięty lub zaśnieżony na brzegu | zmień układ: SH1106 na SSD1306 albo odwrotnie |
| Obraz do góry nogami | „Obróć obraz o 180°” |
| **Obraz stoi, zegar się nie zmienia** | przerwany przewód SDA lub SCK. Moduł trzyma ostatni obraz, więc **dane są nieaktualne**; po naprawie obraz wraca sam, zwykle w ciągu 30 s |

Stan i licznik błędów podaje też `GET display` ([API.md](API.md)).

## Obudowa na szynę DIN
Plik do druku: [`stl/obudowa-oled-1-3-na-szynę-din-to-print.stl`](../stl/obudowa-oled-1-3-na-szynę-din-to-print.stl) (na GitHubie otwiera
się w podglądzie 3D). Model wygenerował Claude, licencja jak całego repozytorium. Obie części są w jednym pliku i leżą płaską stroną na stole.

<img src="images/oled/photo.jpg" alt="Wydrukowana obudowa z działającym wyświetlaczem" width="380">

Wydrukowana obudowa z modułem 1,3″, ustawiona przewodem do góry. Ekran pokazuje przerwę przed ostatnim cyklem programu.

![Obudowa: przód, pokrywa nad obudową, wnętrze](images/oled/enclosure.png)

| Wymiar (odczytany z pliku) | Wartość |
|---|---|
| Obudowa bez zaczepów | 38,1 × 40,0 × 29,4 mm |
| Obudowa z zaczepami | 41,4 × 40,0 × 32,8 mm |
| Okienko | 16,5 × 31,0 mm, ścięte krawędzie |
| Wnętrze | 34,1 × 36,0 mm, ścianki 2 mm |
| Kołki na otwory modułu | Ø 2,6 mm, rozstaw 28,5 × 30,4 mm |
| Rozstaw zaczepów | 35,6 mm, na szynę DIN 35 mm |
| Wycięcie na przewód | 5 × 10,5 mm, obok sprężystego zaczepu |

Składanie według kształtu części:
1. Połóż moduł na czterech kołkach, ekranem do okienka, złączem pinów po stronie sztywnego zaczepu: jest tam wgłębienie na luty.
2. Przewód wyprowadź wycięciem obok sprężystego zaczepu.
3. Wciśnij pokrywę. Jej słupki dociskają moduł do kołków, a zatrzaski wchodzą w dwa boczne otwory.
4. Zawieś obudowę na szynie sztywnym zaczepem i dociśnij stronę ze sprężystym.

Obudowę można też powiesić odwrotnie, przewodem i sprężystym zaczepem do góry. Jeśli obraz jest wtedy do góry nogami, włącz „Obróć obraz
o 180°”.

> **Sprawdzone (2026-12-22):** wydrukowana obudowa pasuje do modułu 1,3″ SH1106 z napisem „1.30"IIC Ver: 3.1”. Trzymanie na szynie DIN nie
> jest jeszcze opisane. Przy innym module porównaj przed drukiem rozstaw otworów i wielkość płytki z tabelą, bo moduły 1,3″ różnią się między sobą.

## Dla rozwijających projekt
- Rysowanie: `components/gc_core/src/display_screens.cpp`, wybór ekranu i łączność: `display.cpp`, sterownik modułu:
  `components/gc_platform/oled.cpp`. Konfiguracja i API: [API.md](API.md).
- Po zmianie ekranów odśwież obrazy: `cmake --build build-host --target gc_oled_screens`, potem `scripts/gen_oled_images.py`.
