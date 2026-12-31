# Przepływomierz YF-B10

Czujnik z turbinką w rurze pokazuje, ile wody płynie (l/min) i ile jej zużyto. Dostępny od firmware 0.7.0
(w przygotowaniu), domyślnie wyłączony.

![Podłączenie: czerwony do plusa osobnego źródła 5 V, czarny do jego minusa i do DGND, żółty do wolnego wejścia DI](images/flow/wiring.svg)

> **Stan (2026-12-31):** na płytce sprawdzone na sucho, przez dmuchanie w czujnik zasilany z pinu 5 V ([próba na stole](#próba-na-stole)):
> liczenie impulsów, zwykłe podlewanie i suma po restarcie. **Jeszcze niesprawdzone:** podłączenie z osobnym źródłem 5 V, praca z wodą
> i dokładność. Test HIL-40 jest w toku ([wyniki](HARDWARE_VALIDATION.md)).

- **Tylko pokazuje pomiar.** Nie zatrzymuje podlewania, nie wykrywa wycieków i nie chroni przed brakiem wody.
- „Brak impulsów” oznacza, że woda stoi **albo** że czujnik jest odłączony. Sterownik tego nie rozróżnia.

## Co jest potrzebne
| Element | Uwagi |
|---|---|
| Przepływomierz YF-B10 | 2–50 l/min, do 1,75 MPa, ±5 % według opisu aukcji |
| Źródło 5 V DC, odizolowane od zasilacza sterownika | osobny zasilacz albo izolowana przetwornica, patrz [niżej](#skąd-wziąć-5-v) |
| Przewód 3-żyłowy, najlepiej ekranowany | do ułożenia na zewnątrz |
| Złączka na 3 przewody | łączy czarny, minus źródła 5 V i DGND |
| Szczelna puszka i filtr wody | puszka na złącza przy czujniku, filtr przed czujnikiem |
| Multimetr | do sprawdzenia przed pierwszym włączeniem |

## Podłączenie
Pozostałe elementy instalacji: [WIRING.md](WIRING.md).

**Wyłącz zasilanie sterownika i źródła 5 V.** Potem połącz:

| Przewód czujnika | Dokąd |
|---|---|
| czerwony | plus źródła 5 V |
| czarny | minus źródła 5 V **i** zacisk **DGND** |
| żółty | wolne wejście DI, na rysunku DI3 |

- **DGND to nie minus zasilacza sterownika.** Wejścia są od niego odizolowane. Bez przewodu do DGND kontrolka wejścia nie zareaguje.
- **Nie łącz DGND z minusem zasilacza sterownika.** To znosi izolację wejść.
- **COM zostaw wolny.** Producent nie podaje, jak jest zasilany w środku.
- **Nie zwiększaj napięcia.** Przy 12 lub 24 V wejście w tym układzie byłoby prawdopodobnie stale aktywne.
- Kolory sprawdź na swoim czujniku. Inny model może mieć inne.

Ekran przewodu, jeśli jest, połącz z DGND tylko od strony sterownika. Drugi koniec zostaw wolny i zaizolowany.

## Skąd wziąć 5 V
![Trzy sposoby: osobny zasilacz 5 V, przetwornica izolowana, przetwornica zwykła](images/flow/power.svg)

- **A, najprościej:** osobny zasilacz 5 V DC, np. ładowarka USB. Powerbank się nie nadaje: wiele z nich wyłącza się przy tak małym poborze.
- **B, jeden zasilacz w skrzynce:** przetwornica DC/DC opisana jako izolowana („isolated”), z wejściem pasującym do zasilacza sterownika.
  Zmierz jej wyjście przed podłączeniem czujnika: proste moduły bez stabilizacji dają przy małym obciążeniu więcej niż 5 V.
- **C, nie na stałe:** zwykła przetwornica ma wspólny minus wejścia i wyjścia, więc łączy DGND z zasilaczem sterownika.

Transformator elektrozaworów daje zwykle 24 V AC. **Nie podłączaj do niego czujnika ani przetwornicy DC/DC.**

## Schemat elektryczny
![Schemat: tranzystor czujnika zwiera wejście DI do DGND, prąd płynie przez transoptor](images/flow/schematic.svg)

Turbinka obraca magnes, a czujnik Halla przełącza tranzystor. Każdy impuls zwiera DI do DGND, tak jak przycisk podłączony do wejścia.

Schemat jest uproszczony. Producent płytki nie publikuje schematu wejść, a sprzedawca czujnika nie podaje rodzaju wyjścia. Rysunek zgadza się
z pomiarami na płytce ([HARDWARE.md](HARDWARE.md)), ale wartości rezystorów nie są znane.

## Montaż w rurze
![Kolejność: zawór odcinający, filtr, przepływomierz, zawory sekcji](images/flow/pipe.svg)

- **Kierunek:** strzałka na korpusie zgodnie z przepływem wody.
- **Miejsce:** za filtrem i przed wszystkimi zaworami sekcji. Czujnik zamontowany dalej zmierzy tylko część wody.
- **Prosta rura:** zostaw prosty odcinek po obu stronach. Dla takich czujników przyjmuje się zwykle ok. 10 średnic rury przed i 5 za;
  sprzedawca YF-B10 nic o tym nie pisze.
- **Małe przepływy:** poniżej 2 l/min, np. na krótkiej linii kroplującej, wskazanie jest tylko orientacyjne.
- **Zima:** opróżnij czujnik razem z instalacją. Zamarzająca woda może go rozsadzić.

## Pierwsze włączenie
1. **Bez zasilania** sprawdź omomierzem, że nie ma przejścia między DGND a minusem zasilacza sterownika.
2. Włącz samo źródło 5 V i zmierz napięcie między czerwonym a czarnym: ok. 5 V, plus na czerwonym.
3. Włącz sterownik i powoli obracaj turbinkę, np. lekko dmuchając. **Kontrolka wejścia ma migać.** Po zatrzymaniu może świecić albo nie,
   zależnie od położenia turbinki.
4. W panelu otwórz **Konfiguracja → Wejścia**, włącz „Licz impulsy przepływomierza”, wybierz wejście i zapisz. Wejście nie może mieć innej
   funkcji, np. STOP lub deszczu.
5. Dmuchnij jeszcze raz: stan zmieni się na „woda płynie”, a ok. 2 s po zatrzymaniu na „brak impulsów”.

Przy dmuchaniu l/min nic nie znaczą. Przed użyciem z wodą kliknij „Zeruj sumę”.

<img src="images/flow/panel-dashboard.png" alt="Karta przepływu na pulpicie (symulator)" width="380">

## Kalibracja
Domyślne ustawienia pochodzą ze wzoru sprzedawcy, `F = 8 × Q − 4`: 480 impulsów na litr i przesunięcie −4 Hz. Po montażu w rurze:

1. Rozwiń „Kalibracja” i kliknij „Zacznij pomiar od zera”.
2. Przepuść znaną ilość wody, najlepiej co najmniej 20 l, ze zwykłym przepływem. Zmierz ją wiadrem albo wodomierzem.
3. Wpisz liczbę litrów, kliknij „Przelicz” i zapisz konfigurację.
4. Powtórz pomiar. Wynik powinien zgadzać się w granicach 5 %.

<img src="images/flow/panel-config.png" alt="Ustawienia i kalibracja przepływomierza w panelu (symulator)" width="560">

## Gdy coś nie działa
| Objaw | Co sprawdzić |
|---|---|
| Kontrolka wejścia nie reaguje | czy czarny jest połączony z DGND, a nie tylko z minusem zasilania. Potem zewrzyj to DI z DGND przewodem: jeśli kontrolka się zapali, wejście jest sprawne |
| Wejście sprawne, kontrolka nadal nie reaguje | odłącz żółty od DI i zmierz żółty–czarny przy lekkim dmuchaniu. Skacze między 0 a 5 V: czujnik działa, sprawdź przewody. Stale 0 albo 5 V: sprawdź zasilanie i kolory |
| Kontrolka świeci stale, także przy obracaniu turbinki | przy szybkich impulsach miganie nie jest widoczne, więc obracaj wolniej. Jeśli dalej świeci, odłącz czujnik i zmierz napięcie zasilania |
| Kontrolka miga, w panelu „brak impulsów” | czy w ustawieniach jest wybrane to samo wejście i czy konfiguracja jest zapisana |
| Nie można zapisać ustawień | wejście ma inną funkcję: usuń ją w ustawieniach wejść albo wybierz inne wejście |
| Wynik różni się od wodomierza | wykonaj kalibrację, sprawdź strzałkę, filtr i prosty odcinek rury |
| Impulsy przy zamkniętej wodzie | woda może naprawdę płynąć (wyciek) albo przewód zbiera zakłócenia: odsuń go od kabli elektrozaworów |

## Próba na stole
Do krótkiej próby wystarczy pin 5 V na płytce. Tak wykonano próbę 2026-12-31.

![Próba na stole: czerwony do pinu 5 V, czarny do minusa zasilacza i do DGND](images/flow/bench.svg)

**Nie zostawiaj tego w instalacji.** Połączenie minusa zasilacza z DGND znosi izolację wejść, a zakłócenia z długiego przewodu trafiałyby
wprost na płytkę sterownika.

## Dla rozwijających projekt
- Decyzje: ADR-063 w [DECISIONS.md](DECISIONS.md). Dane elektryczne: [HARDWARE.md](HARDWARE.md). REST: [API.md](API.md). Home Assistant: [MQTT.md](MQTT.md).
- Kod: `components/gc_core/src/flow.cpp`, licznik impulsów `PulseCounter` w `components/gc_platform/drivers.cpp`.
- Rysunki tworzy `scripts/gen_wiring_images.py`. Zrzuty panelu są z symulatora (`POST sim/flow`).
