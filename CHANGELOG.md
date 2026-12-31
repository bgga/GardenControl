# Changelog

Format: [Keep a Changelog](https://keepachangelog.com/), wersjonowanie semantyczne. Wydania przed walidacją HIL mają status UNVERIFIED_HARDWARE.

Od 2026-12-14 ten plik opisuje **firmware** (wersja w `VERSION`, tagi `vX.Y.Z`). GardenControl Server ma własną wersję
i changelog: [server/CHANGELOG.md](server/CHANGELOG.md) (ADR-038). Wersje do 0.4.3 obejmują oba elementy.

## [Unreleased]

## [0.7.0-rc.1] — 2026-12-31 — niewydana

### Dodane
- **Przepływomierz impulsowy (ADR-063):** czujnik turbinowy na wejściu DI, np. YF-B10. Pulpit pokazuje l/min, częstotliwość i sumę litrów.
  Ustawienia, kalibracja znaną ilością wody i opis podłączenia są w Konfiguracja → Wejścia. Domyślnie wyłączony.
- Home Assistant: encje „Przepływ wody” (L/min) i „Zużycie wody” (L), temat `B/flow/state`.
- API: `config.flow`, `status.flow`, `POST flow/measure` i `POST flow/reset`.
- Obraz commissioning: polecenie `pulses <DI> [s]`.
- Symulator: `POST sim/flow`.

Pomiar tylko informuje. Alarmów wycieku lub braku wody i litrów na sekcję jeszcze nie ma. Na płytce sprawdzone przy dmuchaniu w czujnik:
odczyt, podlewanie i suma po restarcie. Dokładność z wodą jest niesprawdzona, HIL-40 w toku. Podłączenie z rysunkami i schematem: [FLOW_METER.md](docs/FLOW_METER.md).

### Dokumentacja
- [Podłączenie sterownika](docs/WIRING.md): rysunki i schematy zacisków, zasilania, elektrozaworów, przycisków, RS485 i czujników 4–20 mA.
- [Jak działa GardenControl](docs/HOW_IT_WORKS.md): tryby, plan, Cycle & Soak, korekty, zabezpieczenia, dioda, aktualizacja i serwer w obrazkach.
- Poprawka opisu MQTT: ręczny start sekcji działa w każdym trybie uzbrojonym, także automatycznym.

### Poprawione
- MQTT: gdy połączenie z brokerem zerwało się w trakcie kasowania usuniętej sekcji, programu lub czujnika, jego ostatni stan mógł zostać na
  brokerze na stałe. Teraz sterownik dokończy kasowanie przy następnym połączeniu.

### Zgodność
- Konfiguracja z 0.6.0 działa bez zmian. Po powrocie do 0.6.0 sekcja `flow` jest pomijana, reszta zostaje.

## [0.6.0] — 2026-12-27 — wydanie stabilne (raport HIL 0.6.0, Promote 2026-12-27)

Kod sterowania, panelu i API jest taki sam jak w 0.6.0-rc.11; zmieniły się numer wersji i status sprzętu. Na płytce rc.11 pracowała prawie
75 h bez restartu. Bez prób z wodą. Panel pokazuje „SPRZĘT ZWERYFIKOWANY (HIL 0.6.0-rc.11)” (ADR-051).

**Ograniczenia:** jak w 0.5.0. W trybie pobierania (HIL-04) i przy awarii magistrali I2C (HIL-07) przekaźnik zostaje włączony, a po płytkim
spadku napięcia pracujące przekaźniki włączają się na chwilę, zanim firmware wystartuje (HIL-28, ADR-050). Przed podłączeniem zaworów
obowiązkowe niezależne odcięcie ich zasilania (`docs/SAFETY.md`).

**Nie sprawdzono na płytce (decyzja właściciela, ADR-062):** odłączenie przewodu magistrali RS485 i przewodu czujnika, zanik zasilania modułu,
STOP w trakcie wyszukiwania modułów, dwa moduły naraz, czujnik inny niż ciśnienia, dokładność przy ciśnieniu innym niż 1,6 bar oraz zwarcie
przewodów wyświetlacza. Czujniki i wyświetlacz tylko informują i nie sterują podlewaniem.

### Najważniejsze zmiany od 0.5.0
Szczegóły w sekcjach 0.6.0-rc.1…rc.11 niżej.
- **RS485 i czujniki 4–20 mA:** moduł Waveshare Analog Input 8CH, wyszukiwanie i automatyczne adresy, ciśnienie, gleba i inne wielkości albo
  własna skala, alarmy progowe, Home Assistant (ADR-052, 054, 056, 057).
- **Wyświetlacz OLED** przy sterowniku, domyślnie wyłączony (ADR-061, [OLED.md](docs/OLED.md)).
- **Deszcz przerywa trwający program z harmonogramu** (ADR-053).
- **Bezpieczniejsza aktualizacja:** nowa wersja zostaje dopiero po pełnej kontroli po 60 s, inaczej wraca poprzednia (ADR-059).
- **Panel:** czytelne błędy zapisu z przejściem do pola, wybierak godzin startu, szybsze logowanie.
- Poprawki firmware po audycie całego projektu ([raport](docs/AUDIT_0.6.0-rc.6.md)).

### Aktualizacja
- Rozbrój sterownik i zrób eksport JSON. Przez pierwszą minutę po restarcie nie odłączaj zasilania, bo wróci poprzednia wersja.
- **Deszcz działa od razu:** jeśli któreś wejście ma funkcję czujnika deszczu, 60 s deszczu kończy trwający program z harmonogramu.
  Wyłączenie: Konfiguracja → Wejścia.
- Powrót do 0.5.0: ta wersja nie zna ustawień RS485, czujników i wyświetlacza i pomija je, a przy następnym zapisie konfiguracji przepadną.
  Wynika to z kodu, na płytce nie próbowano.

## [0.6.0-rc.11] — 2026-12-23 — pre-release, UNVERIFIED_HARDWARE

Zawiera też zmiany z rc.6–rc.10, które nie wyszły osobno. Poprawki po audycie całego projektu ([raport](docs/AUDIT_0.6.0-rc.6.md)).
Nowe testy HIL-38 i HIL-39 są wymagane od 0.6.0.

### Dodane
- **Wyświetlacz OLED przy sterowniku (od rc.9, ADR-061; na płytce HIL-39, bez próby zwarcia przewodów):** moduł 128×64 z układem SH1106 lub SSD1306 na osobnej
  magistrali I2C (GPIO1 i GPIO2). Pokazuje podlewanie, wsiąkanie, deszcz, alarmy i wybrane ekrany w spoczynku. Domyślnie wyłączony; ustawienia
  i podgląd na żywo w Konfiguracja → Wyświetlacz. Obraz commissioning ma polecenie `oled`. Instrukcja z obrazami wszystkich ekranów i obudową
  do druku: [OLED.md](docs/OLED.md).

### Zmienione
- **Panel, błędy zapisu konfiguracji (od rc.10):** zamiast nazwy technicznej (`adjust_pct: poza zakresem`) panel podaje miejsce i nazwę pola
  z formularza oraz przyczynę, zwykle z wpisaną wartością i dozwolonym zakresem albo przykładem formatu. Błędne pole ma czerwoną ramkę i opis,
  a kliknięcie pozycji na liście prowadzi do niego. Dotyczy zakładek Konfiguracja i RS485.

### Naprawione
- Podpowiedzi zakresów w panelu zgodne z firmware: limity czasu sekcji i cyklu od 60 s, czas serwisowy od 5 s, filtr wejścia do 10 000 ms (rc.10).
- **Aktualizacja firmware (ADR-059):**
  - Nowa wersja zostaje dopiero po pełnej kontroli po 60 s. Dotąd starszy kod zatwierdzał ją po około 32 s, nawet bez działającego
    panelu (F-1).
  - Podlewanie w pierwszych minutach po aktualizacji nie cofa już wersji (F-2).
- **Panel, konfiguracja:** zapis nie nadpisuje już po cichu zmian zrobionych w tym czasie gdzie indziej, na przykład z serwera, jeśli
  w trakcie edycji ustawiono hasło MQTT lub Wi-Fi (F-4). Import przyjmuje każdy plik wyeksportowany z panelu, także większy niż 24 KB
  przez same wcięcia (F-9).
- **Logowanie do panelu (od rc.8, PERF-7):** sterownik liczy skrót hasła co najmniej dwa razy mniejszym nakładem, więc krócej wstrzymuje też
  inne żądania HTTP. Liczba iteracji i zapisane hasło bez zmian. Czas na płytce jeszcze niezmierzony.
- „Rozbrój” tuż po powrocie zasilania anuluje oczekujące ponowne uzbrojenie (F-3).
- Program, którego ostatnią sekcję zatrzymano przed startem albo pominięto, ma w historii koniec (F-10).
- Panel sam ponawia wczytanie konfiguracji, jeśli pierwsza próba się nie udała (F-5), pokazuje programy także przy nietypowej nazwie strefy
  czasowej (F-7), a przyciski trybu i alarmów nie są już podmieniane przy każdym odświeżeniu (F-8).
- Brakujące teksty alarmów i błędów w panelu; nowy test pilnuje, żeby każdy kod miał opis (F-6).
- **Home Assistant (F-11, od rc.7):** encje sekcji i programów usuniętych bez połączenia z brokerem znikają przy następnym połączeniu. To samo
  dotyczy deszczu i wyboru trybu, gdy je wyłączono. Usunięcie czyści też temat stanu, więc sekcja znika również z serwera.
- API (F-12): `429` podaje `Retry-After`, konfiguracja o największym dozwolonym rozmiarze mieści się w żądaniu, strona historii nie gubi
  zdarzeń dopisywanych w tym czasie, brak pamięci przy zapisie konfiguracji daje błąd `internal` zamiast zapisania pustej.

### Zmienione
- Panel, Konfiguracja → Programy: każda godzina startu ma własne pole z wybierakiem i przycisk usuwania, nowe dodaje „Dodaj
  godzinę” (do 8). Dotąd było jedno pole tekstowe i godziny trzeba było wpisywać z dwukropkiem.
- Pole godziny (programy i cisza nocna) po wyczyszczeniu wraca do ostatniej poprawnej wartości.

## [0.6.0-rc.5] — 2026-12-19 — pre-release, UNVERIFIED_HARDWARE

Nowy test HIL-37 jest wymagany od 0.6.0.

### Dodane
- **Dowolny czujnik z liniowym wyjściem 4–20 mA (ADR-057):** RS485 → „Dodaj czujnik” → „Co mierzy”: gleba (wilgotność, temperatura,
  siła ssąca), powietrze, wiatr, poziom wody, nasłonecznienie, prąd elektrozaworów, EC, pH albo własna skala z własną jednostką.
  Skalę podaje się z karty katalogowej, podgląd pokazuje wynik przed zapisem. Przypisanie do sekcji, wygładzanie, alarmy poniżej
  i powyżej progu z histerezą. Wszystko tylko informuje, podlewanie działa jak dotąd.
- **Czujniki w Home Assistant:** encje z jednostką, klasą i własną dostępnością, także dla ciśnienia; temat `B/sensor/<id>/state`.
  Pojawią się same po aktualizacji, jeśli discovery jest włączone.
- Do 16 czujników (było 8). `GET diagnostics`: `memory.rs485_stack_min_free`.
- Symulator: `--sensors-demo` i zakres wejścia w `POST sim/rs485`.

### Zmienione
- Czujnik ciśnienia działa dalej bez ponownej konfiguracji. Pola `mbar`, `current_ua` i `age_ms` bez zmian, doszły `quality`, `value`,
  `unit`, `decimals` i `alarm`.
- `PUT config` bez sekcji `sensors` zostawia czujniki bez zmian (dotąd je usuwał); usuwa je `"sensors":[]`. Starszy klient nie może
  skasować czujnika, którego nie zna (`old_client`).
- Token API może zmieniać czujniki, ale nadal nie magistralę i listę modułów.

### Naprawione
- Konfiguracja, która po zapisaniu przekroczyłaby 24 KB, jest odrzucana przed zastosowaniem. Dotąd działała do restartu i przepadała.

### Uwaga przy powrocie do starszej wersji
- 0.6.0-rc.4 i starsze nie znają nowych typów i **odrzucą całą konfigurację** (start bez sekcji i programów). Przed powrotem usuń nowe
  czujniki albo wyeksportuj konfigurację. Samego ciśnienia to nie dotyczy, o ile czujników nie jest więcej niż 8.

## [0.6.0-rc.4] — 2026-12-19 — pre-release, UNVERIFIED_HARDWARE

### Dodane
- **Automatyczne adresy modułów RS485 (ADR-056):** „Dodaj” nadaje nowemu modułowi (fabrycznie adres 1) pierwszy wolny adres,
  sprawdza go na magistrali i od razu zapisuje w konfiguracji. Moduł już dodany pod adresem 1 ma przycisk „Nadaj wolny
  adres”; czujniki przechodzą razem z nim. Nowe moduły podłączaj po jednym. `POST rs485/assign`. Na płytce niesprawdzone
  (HIL-34, punkty 8 i 9).
- Panel, System → Diagnostyka: przycisk „Skopiuj wszystko” (działa też po zwykłym HTTP).

## [0.6.0-rc.3] — 2026-12-19 — pre-release, UNVERIFIED_HARDWARE

### Dodane
- **Czujnik ciśnienia 4–20 mA na module RS485 (ADR-054):** RS485 → „Dodaj czujnik”: moduł, wejście, ciśnienie przy 4 i 20 mA,
  korekta i przycisk „Ustaw zero”. Pulpit pokazuje ciśnienie w barach, a gdy go nie ma, przyczynę: brak sygnału, koniec
  zakresu, moduł nie odpowiada. Tylko informacja, bez wpływu na podlewanie. Sekcja konfiguracji `sensors`, pole `sensors`
  w `GET status` i `GET rs485`. Prawdziwy czujnik i ciśnienie: HIL-36, wymagany od 0.6.0.

## [0.6.0-rc.2] — 2026-12-19 — pre-release, UNVERIFIED_HARDWARE

### Dodane
- **Deszcz przerywa trwający program z harmonogramu (ADR-053):** po 60 s nieprzerwanego deszczu (ustawiane 10–600 s)
  sekcja i zawór główny zamykają się normalnie, reszta programu przepada, sterownik zostaje uzbrojony. Pulpit pokazuje
  odliczanie, historia powód „deszcz”. Podlewania uruchomionego ręcznie deszcz nie przerywa.
  **Działa od razu po aktualizacji**, jeśli któreś wejście ma funkcję czujnika deszczu; wyłączenie: Konfiguracja → Wejścia.
  Niesprawdzone na płytce (HIL-35, wymagany od 0.6.0).

## [0.6.0-rc.1] — 2026-12-19 — pre-release, UNVERIFIED_HARDWARE

### Dodane
- **RS485 (ADR-052):** nowa zakładka panelu: ustawienia magistrali, wyszukiwanie modułów, lista modułów z bieżącymi
  odczytami i opis podłączenia. Obsługiwany moduł: Waveshare Modbus RTU Analog Input 8CH. Tylko odczyt, domyślnie
  wyłączone, bez wpływu na podlewanie. `GET rs485`, `POST rs485/scan`, sekcja konfiguracji `rs485`.
  Niesprawdzone na płytce (HIL-34, wymagany od 0.6.0).

### Zmienione
- Echo transceivera RS485 jest wykrywane samo; usunięta opcja `CONFIG_GC_RS485_ECHO`.
- Dolny pasek panelu na telefonie: szerokość zakładek zależy od ich nazw (zakładek jest teraz siedem).

### Naprawione
- Panel: otwarta, niezmieniana strona konfiguracji pokazywała stare wartości po zmianie zrobionej z serwera lub innej
  przeglądarki, a „Zapisz” po cichu przywracało je na sterowniku. Teraz strona odświeża się sama.

## [0.5.0] — 2026-12-19 — wydanie stabilne (raport HIL 0.5.0, Promote 2026-12-19)

Kod sterowania, panelu i API jest taki sam jak w 0.5.0-rc.7; zmieniły się numer wersji i status sprzętu. Na płytce
HIL-28…33 pass na wersjach 0.5.0-rc.3…rc.7, rc.7 pracowała bez restartu ponad 37 h. Bez prób z wodą. Panel pokazuje
„SPRZĘT ZWERYFIKOWANY (HIL 0.5.0-rc.7)”: status w obrazie pochodzi z raportu wersji próbnej (ADR-051).

**Ograniczenia:** w trybie pobierania (HIL-04) i przy awarii magistrali I2C (HIL-07) przekaźnik zostaje włączony,
a po płytkim spadku napięcia pracujące przekaźniki włączają się na chwilę, zanim firmware wystartuje (HIL-28, ADR-050).
Przed podłączeniem zaworów obowiązkowe niezależne odcięcie ich zasilania (`docs/SAFETY.md`).

### Najważniejsze zmiany od 0.4.1
Szczegóły w sekcjach 0.4.2…0.5.0-rc.7 niżej.
- **Harmonogram i korekty:** dni co N, parzyste i nieparzyste, program tylko w części roku, korekta miesięczna
  i korekta sekcji (ADR-047/048).
- **Cycle & Soak** z przeplataniem sekcji, szybki test wszystkich sekcji w trybie serwisowym, liczniki załączeń i czasu
  pracy (ADR-041…043).
- **Po zaniku zasilania** opcjonalne ponowne uzbrojenie i dokończenie podlewania, domyślnie wyłączone (ADR-040).
- **Przycisk uzbrojenia** na wejściu cyfrowym i osobny kolor diody dla każdego trybu (ADR-045).
- **Panel sterownika** z podstronami i w stylu GardenControl Server (ADR-049).
- **MQTT:** stany i zdarzenia bez opóźnień i bez utraty w czasie podlewania (ADR-044).
- **Wydania:** firmware i serwer mają osobne wersje (ADR-038).

### Aktualizacja
- Z 0.5.0-rc.3 i rc.4: na czas wysyłania wyłącz MQTT w panelu sterownika (ADR-046). Z 0.4.x i pozostałych
  wersji 0.5.0-rc wystarczy rozbroić sterownik.
- Przed powrotem do starszej wersji zrób eksport JSON i ustaw funkcję wejścia „przycisk uzbrojenia” na „brak”; firmware
  do 0.5.0-rc.3 włącznie odrzuca taką konfigurację i startuje z domyślną.

## [0.5.0-rc.7] — 2026-12-17 — pre-release, UNVERIFIED_HARDWARE

Panel sterownika w stylu GardenControl Server. Zawiera wszystko z 0.5.0-rc.6. Sterowanie, API, konfiguracja i protokół
bez zmian. HIL-31…33 pass na wcześniejszych wersjach 0.5.0-rc; HIL-28…30 nie są jeszcze wykonane, więc obraz zgłasza
`UNVERIFIED_HARDWARE`. Ograniczenie HIL-04 obowiązuje dalej: niezależne odcięcie zasilania zaworów (`docs/SAFETY.md`).

### Zmieniono
- **Wygląd panelu zbliżony do serwera** (prośba właściciela, ADR-049): te same kolory, karty, przyciski, przełączniki,
  plakietki i ikony, także w trybie ciemnym. Menu z boku na szerokim ekranie i na dole w telefonie; STOP jest zawsze
  widoczny u góry.
- Pulpit: niebieskie pole z odliczaniem w czasie podlewania, karty ułożone w kolumny. Programy: godziny, dni tygodnia
  i czas osobno. Historia: kolor rodzaju zdarzenia, na telefonie dwa wiersze zamiast czterech wąskich kolumn.
- Planowane czasy słowami („1 min 40 s”), jak w serwerze; odliczanie nadal zegarem.
- Panel po kompresji: około 41 KB (wcześniej 36 KB). Bez nowych zależności, czcionek i wykresów.

## [0.5.0-rc.6] — 2026-12-17 — pre-release, UNVERIFIED_HARDWARE

Bogatszy harmonogram i korekty czasu podlewania. Zawiera wszystko z 0.5.0-rc.5. Testy płytki HIL-28…30 i część HIL-33
nie są jeszcze wykonane, więc obraz zgłasza `UNVERIFIED_HARDWARE`. Ograniczenie HIL-04 obowiązuje dalej: niezależne
odcięcie zasilania zaworów (`docs/SAFETY.md`). Istniejąca konfiguracja działa bez zmian.

### Dodano
- **Dni podlewania programu** (ADR-047): wybrane dni tygodnia jak dotąd, co N dni (2–30) od wybranej daty, dni
  nieparzyste albo parzyste.
- **Program tylko w części roku** (ADR-047), np. od 1 maja do 30 września, co roku; okres może przechodzić przez Nowy
  Rok. Start ręczny działa przez cały rok. Najbliższy start widać do roku naprzód.
- **Korekta miesięczna i korekta sekcji** (ADR-048): tabela 12 procentów (domyślnie wyłączona) i procent przy każdej
  sekcji. Mnożą się z korektą globalną; maksymalny czas sekcji zawsze obowiązuje. Dotyczą programów, nie ręcznego startu
  sekcji. Karta programu pokazuje czas „dziś z korektą”.

### Zmieniono
- Walidacja limitu cyklu i liczby cykli programu liczy miesiąc z najwyższą korektą.
- „Korekta sezonowa” w panelu nazywa się teraz „Korekta globalna” i ma własną kartę w Konfiguracja → Ogólne.

## [0.5.0-rc.5] — 2026-12-16 — pre-release, UNVERIFIED_HARDWARE

Poprawka aktualizacji firmware przy włączonym MQTT (ADR-046). Zawiera wszystko z 0.5.0-rc.4. Nowy test płytki HIL-33
(obok HIL-28…32) jest wymagany od 0.5.0, więc obraz zgłasza `UNVERIFIED_HARDWARE`, dopóki raport HIL ich nie obejmie.
Ograniczenie HIL-04 obowiązuje dalej: niezależne odcięcie zasilania zaworów (`docs/SAFETY.md`).

**Aktualizacja z 0.5.0-rc.3 lub rc.4:** na czas wysyłania wyłącz MQTT w panelu sterownika (Konfiguracja → Sieć i MQTT),
potem włącz je z powrotem i uzbrój sterownik. Błąd jest w wersji, która odbiera obraz, więc od rc.5 nie będzie to
potrzebne.

### Poprawiono
- **Aktualizacja firmware przy połączonym MQTT** (ADR-046): 0.5.0-rc.3 i rc.4 resetowały się (`task_wdt`) po około 5 s
  wysyłania obrazu, z panelu i z serwera. Działająca wersja zostawała, ale sterownik startował rozbrojony. Odbiornik robi
  teraz krótkie przerwy w zapisie pamięci flash. Na płytce niesprawdzone (HIL-33).

## [0.5.0-rc.4] — 2026-12-16 — pre-release, UNVERIFIED_HARDWARE

Uzbrajanie przyciskiem na wejściu cyfrowym i osobny kolor diody dla każdego trybu (ADR-045). Zawiera wszystko
z 0.5.0-rc.3. Nowy test płytki HIL-32 (obok HIL-28…31) jest wymagany od 0.5.0, więc obraz zgłasza `UNVERIFIED_HARDWARE`,
dopóki raport HIL ich nie obejmie. Ograniczenie HIL-04 obowiązuje dalej: niezależne odcięcie zasilania zaworów
(`docs/SAFETY.md`).

### Dodano
- **Przycisk uzbrojenia** (ADR-045, prośba właściciela): nowa funkcja wejścia cyfrowego `arm`. Przytrzymanie przez 1 s
  uzbraja sterownik do trybu automatycznego na tych samych warunkach co z panelu. Potwierdzenie: dioda zielona szybko
  miga przez 2 s i dźwięk krótki + długi; odmowa: dioda czerwona szybko miga i dwa długie dźwięki (wyłącznik
  `signals.beep_arm`). Tylko styk NO; przycisk zablokowany albo zwarty przy starcie nie uzbraja. Na płytce niesprawdzone
  (HIL-32, wymagany od 0.5.0).

### Zmieniono
- **Dioda: osobny kolor dla każdego trybu** (ADR-045): rozbrojony żółta, ręczny fioletowa, serwis turkusowa, automat
  zielona, podlewanie niebieska (czystszy odcień). Ostrzeżenie, awaria i STOP nadal czerwone, rozróżniane miganiem.
  `GET status` → `signals.led`: zamiast `standby` wartości `disarmed`, `manual_idle`, `service_idle`. Opis kolorów
  w panelu: Konfiguracja → Sygnalizacja.

### Poprawiono
- Panel: opis diody i brzęczyka na pulpicie zostawał nieaktualny (np. „czerwona — STOP” po zgaśnięciu), aż do następnej
  zmiany stanu sterownika.

### Uwaga
- Firmware do 0.5.0-rc.3 włącznie nie przyjmie konfiguracji z funkcją `arm` i wystartuje z domyślną (bez sekcji,
  programów i MQTT). Przed powrotem do starszej wersji ustaw funkcję tego wejścia na „brak” albo zrób eksport JSON.

## [0.5.0-rc.3] — 2026-12-15 — pre-release, UNVERIFIED_HARDWARE

Poprawka MQTT w czasie podlewania (ADR-044): opóźnienia 25–30 s i utracone stany, przez które serwer pokazywał
zakończony program jako „pracuje”. Zawiera wszystko z 0.5.0-rc.2. Nowy test płytki HIL-31 (obok HIL-28…30) jest
wymagany od 0.5.0, więc obraz zgłasza `UNVERIFIED_HARDWARE`, dopóki raport HIL ich nie obejmie. Ograniczenie HIL-04
obowiązuje dalej: niezależne odcięcie zasilania zaworów (`docs/SAFETY.md`).

### Poprawiono
- **MQTT w czasie podlewania** (ADR-044): wiadomości ze sterownika docierały do brokera z opóźnieniem 25–30 s, a
  część przepadała, bo kolejka esp-mqtt wysyłała około jednej wiadomości na sekundę i po cichu usuwała starsze niż
  30 s. Skutek na płytce: serwer pokazywał program jako „pracuje” po jego zakończeniu. Teraz kolejka opróżnia się bez
  opóźnień, usunięte wiadomości są zgłaszane (`mqtt.outbox_deleted`) i sterownik wysyła wtedy stan ponownie, a stany
  sekcji i programów (retained) idą też co 5 min bez zmiany. Na płytce niesprawdzone (HIL-31).

## [0.5.0-rc.2] — 2026-12-15 — pre-release, UNVERIFIED_HARDWARE

Szybki test sekcji w trybie serwisowym, Cycle & Soak z przeplataniem sekcji i liczniki eksploatacyjne (ADR-041…043,
decyzje potwierdzone przez właściciela 2026-12-15). Zawiera wszystko z 0.5.0-rc.1. Nowe testy płytki HIL-29 i HIL-30
(obok HIL-28) są wymagane od 0.5.0, więc obraz zgłasza `UNVERIFIED_HARDWARE`, dopóki raport HIL ich nie obejmie.
Ograniczenie HIL-04 obowiązuje dalej: niezależne odcięcie zasilania zaworów (`docs/SAFETY.md`).

### Dodano
- **Szybki test sekcji w trybie serwisowym** (ADR-041, prośba właściciela): jeden przycisk na pulpicie panelu włącza
  po kolei każdą włączoną sekcję na ustawiony czas (domyślnie 10 s, najwyżej `limits.service_max_s`), bez przerwy
  między sekcjami. Break-before-make zostaje (kolejna sekcja dopiero po potwierdzonym wyłączeniu poprzedniej), zawór
  główny otwarty do końca testu. Przerwanie: „Przerwij test” (tryb serwisowy zostaje) albo STOP. REST:
  `POST service/test`, `POST service/test/stop`, `GET status` → `service_test`. Na płytce niesprawdzone (HIL-29).
- **Cycle & Soak z przeplataniem sekcji** (ADR-042, P1): sekcja ma `cycle_s` (najdłuższy cykl, 0 = wyłączone) i
  `soak_s` (minimalne wsiąkanie), program `interleave` (domyślnie włączone). W programach czas sekcji jest dzielony
  na równe cykle; z przeplataniem w czasie wsiąkania jednej sekcji podlewają inne, bez niego przebieg czeka. Nowa
  faza `soak` (wszystko zamknięte, zawór główny też). Ręczny start sekcji i test serwisowy bez podziału. Cykle
  przechodzą przez zanik zasilania (ADR-040). Panel: pola w Konfiguracja → Sekcje / Programy, odliczanie
  wsiąkania na pulpicie, numer cyklu w kolejce.
- **Liczniki eksploatacyjne** (ADR-043): załączenia i czas pracy każdego przekaźnika, otwarcia i czas pracy każdej
  sekcji (zaworu) i zaworu głównego, z datą początku liczenia; zapis w NVS najwyżej raz na minutę. Panel: System →
  Liczniki (zerowanie pojedynczo lub wszystkich, tylko sesją hasłem). REST: `GET usage`, `POST usage/reset`.

## [0.5.0-rc.1] — 2026-12-14 — pre-release, UNVERIFIED_HARDWARE

Opcjonalne ponowne uzbrojenie i dokończenie przerwanego podlewania po zaniku zasilania (ADR-040, domyślnie
wyłączone). Nowy test płytki HIL-28 jest wymagany od 0.5.0, więc obraz zgłasza `UNVERIFIED_HARDWARE`, dopóki raport
HIL go nie obejmie. Ograniczenie HIL-04 obowiązuje dalej: niezależne odcięcie zasilania zaworów (`docs/SAFETY.md`).

### Dodano
- **Po zaniku zasilania** (ADR-040, decyzja właściciela; obie opcje domyślnie wyłączone, zmiana tylko sesją hasłem
  w panelu, Konfiguracja → Ogólne): sterownik może wrócić do trybu `auto`/`manual` sprzed zaniku lub spadku
  zasilania i dokończyć przerwane podlewanie (reszta sekcji i dalsze kroki), jeżeli od przerwania minęło nie więcej
  niż limit (domyślnie 60 min, według RTC z baterią albo SNTP). Nigdy po panice, watchdogu, restarcie z panelu,
  aktualizacji, z FAULT, z trybu serwisowego ani po rozbrojeniu; najwyżej 3 wznowienia jednego przebiegu. Przycisk
  RESET na płytce działa jak zanik zasilania. Na pulpicie panelu informacja, gdy wznowienie czeka na czas;
  `GET status` → `boot.rearm_pending`, `resume_pending`, `resume_until`. Na płytce niesprawdzone (HIL-28).
- **Historia:** sekcja i program przerwane restartem dostają przy starcie zdarzenie `interrupted` (przyczyna resetu,
  czas podlewania z ostatniego zapisu postępu) — wcześniej był tylko start (uwaga z HIL-20).

### Zmieniono
- **Wydania:** osobne wersjonowanie firmware i serwera (ADR-038). Firmware: `VERSION`, tagi `vX.Y.Z`, `release.yml`
  (już bez obrazu i paczki serwera), tytuł wydania „GardenControl Firmware X”. Serwer: `server/VERSION`, tagi
  `server-vX.Y.Z`, nowy `release-server.yml`. Strona instalatora pomija wydania serwera.

## [0.4.3] — 2026-12-14 — pre-release, płytka zweryfikowana (HIL 0.4.1)

Panel sterownika: zakładka System podzielona na podstrony. Kod sterowania, API i format konfiguracji bez zmian
względem 0.4.2. Ograniczenie HIL-04 obowiązuje dalej: niezależne odcięcie zasilania zaworów (`docs/SAFETY.md`).

### Zmieniono
- **Panel sterownika, zakładka System:** podzielona na podstrony jak Konfiguracja (Ogólne: język i hasło, Tokeny API,
  Aktualizacja firmware, Diagnostyka: test diody i brzęczyka, diagnostyka, w symulatorze i obrazie testowym ich
  panele). Tokeny i diagnostyka są pobierane z urządzenia dopiero po otwarciu ich podstrony. Adres
  `#system/<podstrona>` otwiera podstronę.

## [0.4.2] — 2026-12-14 — pre-release, płytka zweryfikowana (HIL 0.4.1)

Panel sterownika: zakładka Konfiguracja podzielona na podstrony. Kod sterowania, API i format konfiguracji bez zmian
względem 0.4.1. Ograniczenie HIL-04 obowiązuje dalej: niezależne odcięcie zasilania zaworów (`docs/SAFETY.md`).

### Dodano
- **Raport HIL 0.4.1** (`docs/hil-reports/0.4.1.json`): wyniki przeniesione z 0.4.0, obraz sterownika z wydania
  sprawdzony na płytce po nocy pracy i cyklu programu z harmonogramu; commissioning zamknięty decyzją właściciela.
- **Raport HIL: pole `board_checked_images`** — które obrazy z wydania uruchomiono na płytce; bramka sprawdza jego
  format.

### Zmieniono
- **Panel sterownika, zakładka Konfiguracja:** podzielona na podstrony (Ogólne, Sekcje, Programy, Wejścia,
  Sieć i MQTT, Sygnalizacja) z drugim rzędem zakładek; wcześniej wszystkie karty były na jednej długiej stronie.
  Zmiany ze wszystkich podstron zapisuje jeden przycisk „Zapisz”. Błędy walidacji zostają widoczne na każdej
  podstronie i prowadzą do właściwej, a zakładka z błędami pokazuje ich liczbę. Adres `#config/programs` otwiera
  podstronę.
- **Promote:** notatki wydania stabilnego mówią, że obrazy sprawdzono na płytce, tylko gdy wynika to z raportu
  (`board_checked_images`); wcześniej pisały to zawsze. Notatki `v0.4.1` poprawione ręcznie (commissioning nie
  był uruchomiony na płytce).
- **Dokumentacja:** 0.4.1 jako wydanie stabilne (README, FIRST_FLASH, SERVER, DEPLOYMENT, STATUS).
- **Dokumentacja:** przegląd stanu po wydaniu 0.4.0 — README, STATUS, REQUIREMENTS, ROADMAP, SAFETY, HARDWARE, TESTING,
  FIRST_FLASH (pliki z wydania 0.4.0), DEPLOYMENT, SERVER, SECURITY (wspierane wersje), HYBRID_ARCHITECTURE.
- **Instalator przeglądarkowy:** ostrzeżenie rozróżnia wydania stabilne (HIL zaliczony, bez prób z wodą) od
  pre-release `UNVERIFIED_HARDWARE`; wcześniej twierdziło, że firmware nie był testowany na płytce.

## [0.4.1] — 2026-12-13 — wydanie stabilne (raport HIL 0.4.1, Promote 2026-12-14)

Sterownik pokazuje status sprzętu z raportu HIL (ADR-037), Promote poprawia tytuł i notatki wydania stabilnego.
Kod sterowania bez zmian względem 0.4.0. Ograniczenie HIL-04 obowiązuje dalej: niezależne odcięcie zasilania zaworów
(`docs/SAFETY.md`).

### Dodano
- **Status sprzętu `HIL_VALIDATED` (ADR-037):** build z zaliczonym raportem HIL obejmującym jego wersję
  (`docs/hil-reports/`, `scripts/hil_status.py`) zgłasza `hw_status` `HIL_VALIDATED` i `hil_report`; panel
  sterownika pokazuje „SPRZĘT ZWERYFIKOWANY (HIL 0.4.0)”, serwer zieloną odznakę. Serwer odczytuje status także
  przez REST (wcześniej tylko z MQTT `meta`). Obraz `v0.4.0` zostaje z `UNVERIFIED_HARDWARE`.

### Zmieniono
- **Promote release:** po oznaczeniu wydania jako stabilnego workflow zmienia też tytuł (bez
  „(UNVERIFIED_HARDWARE)”) i początek notatek: informacja o walidacji, odnośnik do raportu HIL, przyjęte ograniczenia.

## [0.4.0] — 2026-12-13 — pierwsze wydanie stabilne (HIL zaliczony)

Pierwsze wydanie po pełnej sesji stołowej (sesje 1–3, `docs/HARDWARE_VALIDATION.md`). Obrazy z wydania sprawdzone
na płytce, raport `docs/hil-reports/0.4.0.json`, „Promote release” 2026-12-13 — wydanie stabilne (*Latest*). Testy
bez obciążeń; obraz zbudowano przed raportem, więc sam zgłasza `hw_status` `UNVERIFIED_HARDWARE` (ADR-037). HIL-04 przyjęte jako ograniczenie sprzętu (ADR-035): przekaźnik może pozostać załączony
w trybie pobierania i przy awarii I2C (HIL-07) — nie podłączaj zaworów bez niezależnego odcięcia ich zasilania
(`docs/SAFETY.md`, ADR-031). Modbus RTU poza zakresem tego wydania.

### Dodano
- **Obraz testowy z symulacją awarii I2C (ADR-036):** `scripts/build-bench.sh` → `dist/<wersja>-bench/`, opcja
  `CONFIG_GC_BENCH_FAULT_INJECT`, `POST /api/v1/bench/i2c_fault` (tylko sesja hasła), `hw_status` `BENCH_TEST`,
  karta „Test awarii I2C” w panelu, odznaka w serwerze. Do HIL-07, HIL-24 (FAULT) i HIL-25 (alarm krytyczny).
  Build wydania i bramka wersji stabilnej odrzucają tę opcję. Testy: `tests/test_bench.cpp`.
- **Dioda stanu, pulsacja:** opcja `signals.led_breathe` (panel: Konfiguracja → Sygnalizacja, domyślnie wyłączona) —
  w stanach spokojnych (rozbrojony, automat, podlewanie) dioda płynnie pulsuje zamiast świecić stale; ostrzeżenia,
  FAULT i STOP bez zmian, w ciszy nocnej stałe przyciemnione światło. Zadanie sygnalizacji i tak działa co 20 ms.

### Zmieniono
- **Walidacja sprzętu (sesja stołowa 3, `0.4.0-rc.1`):** zaliczone HIL-01, 03, 06, 07, 09, 10, 17, 21, 23, 24, 25, 27;
  HIL-11 i HIL-18 zamknięte decyzją właściciela. Szczegóły: `docs/HARDWARE_VALIDATION.md`.
- **Bramka wersji stabilnej (ADR-035):** HIL-04 jako przyjęte ograniczenie sprzętu (`ACCEPTED` w raporcie,
  warunek: niezależne odcięcie zasilania zaworów); Modbus RTU poza zakresem wersji stabilnej od 0.4.0 — HIL-13 nie
  jest wymagany, a bramka sprawdza, że obrazy wydania są zbudowane bez Modbus.

### Poprawiono
- **Serwer:** wersja firmware sterownika połączonego tylko przez REST (bez MQTT) była odczytywana wyłącznie przy
  dodaniu; po aktualizacji serwer dalej pokazywał starą. Teraz odświeża ją z `GET status` (audyt `device_fw_version`).
- **Firmware, pamięć:** dokumenty JSON (np. strona 100 zdarzeń historii) zajmowały do około 100 KB wewnętrznej RAM
  w drobnych przydziałach; `internal_min_free` spadał do 40–52 KB. cJSON przydziela teraz z PSRAM.
- **Panel sterownika:** po „Dodaj sekcję”, usunięciu kroku i innych zmianach w tej samej zakładce strona
  przeskakiwała na górę; teraz zostaje w miejscu.
- **Docker Compose:** `GC_REST_POLL_S` (`docs/SERVER.md`) nie był przekazywany do kontenera serwera; teraz jest
  (domyślnie 5 s).

## [0.4.0-rc.1] — 2026-12-13 — pre-release, UNVERIFIED_HARDWARE

Aktualizacja firmware przez panel i z GardenControl Server, Wi-Fi jako drugie łącze, PSRAM. Na płytce: HIL-26
zaliczony dla aktualizacji z panelu (bez przerwań w trakcie, rollbacku i wysyłki z serwera), HIL-27 częściowo
(`docs/HARDWARE_VALIDATION.md`, sesja stołowa 2). Ograniczenia 0.3.0-rc.1 obowiązują dalej (HIL-04: przekaźnik
w trybie pobierania). Nie podłączaj zaworów bez niezależnego odcięcia ich zasilania (`docs/SAFETY.md`).

### Dodano
- **Aktualizacja firmware przez panel lokalny (OTA, ADR-032):** `POST /api/v1/ota`, karta „Aktualizacja firmware” w
  zakładce System.
  - Tylko sesja hasła, tylko przy rozbrojonym i bezczynnym sterowniku. Silnik zakłada blokadę konserwacji
    (`maintenance` w `GET status`), która odrzuca uzbrojenie i zmianę konfiguracji do restartu.
  - Kontrola: typ obrazu (znacznik `GC-IMAGE-KIND`), opcjonalny SHA-256 z `SHA256SUMS`, kontrola obrazu ESP-IDF, nazwa
    projektu. Bez podpisu (decyzja właściciela).
  - Nowa wersja startuje na próbę: zatwierdza się po 60 s poprawnej pracy, inaczej bootloader wraca do poprzedniej.
  - Symulator: te same kontrole, zapis symulowany. Diagnostyka `ota`, zdarzenia `ota_*`, kody błędów `must_disarm`,
    `maintenance`, `ota_*`. Kconfig `GC_OTA_CONFIRM_AFTER_S`, `GC_OTA_CONFIRM_DEADLINE_S`.
  - Testy: `tests/test_ota.cpp` (7 przypadków, `gc_tests` 143/143). Na płytce: HIL-26 (wymagany od 0.4.0).
- **Wi-Fi jako drugie łącze (ADR-033):** `network.mode` (`ethernet` domyślnie, `wifi`, `both` z pierwszeństwem
  Ethernetu) i `network.wifi_ssid`; hasło jako sekret tylko do zapisu (`POST secrets/wifi`, tylko sesja hasła).
  WPA2/WPA3, DHCP, ponowne łączenie z odstępem 1–60 s. Diagnostyka `network.wifi`. Panel: tryb łącza, SSID i hasło
  w karcie sieci. Commissioning: `wifi_scan`. Symulator bez radia (zapisuje konfigurację). Testy: `tests/test_wifi.cpp`
  (`gc_tests` 147/147).
  Na płytce: HIL-27.
- **Aktualizacja firmware z GardenControl Server (ADR-034):** token API może mieć uprawnienie `firmware`
  (domyślnie wyłączone, nadawane tylko przy tworzeniu w panelu sterownika, zapis `t2`; tokeny bez uprawnienia zostają
  w formacie 0.3.x). `POST ota` przyjmuje sesję albo taki token; `GET info` → `caps` `ota_v1`. Serwer: pobranie obrazu
  sterownika z wydania GitHub (`POST /api/firmware/import`, sprawdzenie z SHA256SUMS, wersji i znacznika), wysyłka
  tylko zweryfikowanych obrazów do rozbrojonego sterownika (`POST /api/devices/{id}/firmware`, zadanie w tle, stan
  w `GET /api/firmware` → `jobs`), audyt, migracja bazy 2, `GC_RELEASES_REPO`. UI serwera: Ustawienia → Firmware.
  Testy: `test_ota.cpp` (uprawnienie, zapis, odczyt), `test_firmware_ota.py` (4), symulator przez klienta REST serwera.
- **PSRAM włączony** (8 MB octal, potwierdzony w HIL-01): bufory Wi-Fi i lwIP oraz duże alokacje. Diagnostyka
  `memory.psram`, `memory.internal_free`, `memory.internal_min_free`; commissioning `info` pokazuje rozmiar PSRAM.

### Poprawiono
- **Panel sterownika, Konfiguracja:** karty nie stykają się, dwie kolumny kart ustawień zamiast siatki z pustymi polami,
  pola i pola wyboru wyrównane w wierszach, dwie kolumny krótkich pól na telefonie, kroki programu w jednej linii,
  pasek zakładek pokazuje aktywną zakładkę; przy haśle Wi-Fi przycisk miał napis „Zapisz hasło MQTT”.
- **Serwer:** alarmu sterownika, który zniknął z listy sterownika (np. po restarcie), nie dało się potwierdzić
  (`rejected: not_found`); teraz jest potwierdzany na serwerze.

## [0.3.0-rc.1] — 2026-12-13 — pre-release, UNVERIFIED_HARDWARE

Pierwsze wydanie GitHub z architekturą hybrydową i wynikami pierwszej sesji na płytce. **Nie jest wersją
stabilną:** HIL-04 niezaliczony (przekaźnik zostaje włączony w trybie pobierania, ADR-031), HIL-06, HIL-13 i HIL-23
niewykonane, część testów zaliczona częściowo (`docs/HARDWARE_VALIDATION.md`, rozdz. 4–5). Nie podłączaj zaworów
bez niezależnego odcięcia ich zasilania (`docs/SAFETY.md`). Zawartość: wszystkie zmiany opisane niżej, od 0.2.0.
Strona instalatora (ESP Web Tools) na GitHub Pages, sterowana zmienną `GC_PAGES` (`docs/CI_CD.md` rozdz. 5).

Architektura hybrydowa: autonomiczny sterownik + opcjonalny GardenControl Server (ADR-024…027).

### Pierwsze testy na płytce (2026-12-12/13, `docs/HARDWARE_VALIDATION.md` rozdz. 5)
- Pierwsza sesja stołowa na Waveshare ESP32-S3-ETH-8DI-8RO (wariant bez PoE), bez obciążeń. Wykonano HIL-01…05,
  07…12, 14…22, 24 i 25; zaliczone m.in. mapowanie przekaźników, wejście STOP, zanik zasilania w trakcie podlewania,
  STOP pod obciążeniem (6 ms), zapis historii a STOP, karta SD a start.
- **HIL-04 nie przeszedł (ograniczenie sprzętu):** przekaźnik załączony przed wejściem w tryb pobierania zostaje
  załączony. `SAFETY.md`: niezależne odcięcie zasilania zaworów jest obowiązkowe; przed wgrywaniem firmware STOP
  i odcięcie zasilania.
- Kconfig według pomiarów: `GC_LED_ORDER_GRB` domyślnie `n` (dioda na płytce przyjmuje RGB), `GC_BUZZER_FREQ_HZ`
  domyślnie 4000.
- Commissioning: polecenie `i2c_fault <n> <ms> CONFIRM` (HIL-07, awaria I2C bez zwierania linii).
- `FIRST_FLASH.md`: kroki dla Windows 11 (PowerShell) i esp-idf-monitor zamiast `miniterm` (wbudowane USB
  odłącza się przy każdym resecie układu).

### Dodano (firmware, addytywnie — rdzeń bezpieczeństwa bez zmian)
- Protokół serwer↔sterownik `proto` 1 (`docs/PROTOCOL.md`): retained `B/meta` (wersja, `boot_id`, revision, ostatni `seq`, `caps`), strumień `B/event`, `cmd_result` z `proto`/`boot_id`/`ts` i `request_id` także dla STOP, polecenie `mode` w JSON, `revision` w `B/state`, `proto`/`caps`/`boot_id` w `GET info`, `boot_id` w `GET status`.
- Tokeny API (`gct_…`, maks. 4, w NVS tylko SHA-256): `GET/POST auth/tokens`, `POST auth/tokens/{id}/revoke`; bez prawa do zarządzania hasłem, tokenami i sekretem MQTT; zmiana hasła unieważnia tokeny.
- Symulator: `--device-id` (kilka symulatorów jednocześnie).

### Dodano (firmware — lokalna sygnalizacja, ADR-030)
- **Dioda stanu RGB** (WS2812, GPIO38, RMT) i **brzęczyk** (GPIO46, LEDC PWM). Tylko informacyjnie: osobne zadanie o najniższym priorytecie, czyta migawkę stanu i zdarzenia, nie steruje wyjściami.
  - Kolory diody: żółty (gotowy, bez automatu), zielony (automat), niebieski (podlewanie), czerwony migający wolno (ostrzeżenie) lub szybko (awaria / alarm krytyczny), czerwony 2 s po STOP.
  - Dźwięki: potwierdzenie STOP (także w ciszy nocnej); alarm krytyczny co 10 min do potwierdzenia; opcjonalnie start i koniec podlewania.
  - Konfiguracja `signals`: jasność dzienna i nocna, wyłączniki, cisza nocna. Brak sekcji oznacza wartości domyślne.
- Dioda gaszona przy starcie zaraz po bezpiecznym wyłączeniu przekaźników, bo WS2812 zachowuje kolor przez reset.
- REST: pole `signals` w `GET status`, `POST signals/test`; diagnostyka `status_led_ok`, `buzzer_ok`, `signal_errors`.
- Panel sterownika: wskaźnik sygnalizacji na pulpicie, sekcja „Sygnalizacja” w konfiguracji, test w zakładce System.
- Symulator: ta sama logika (oznaczona jako symulowana), licznik `buzzer_beeps` w diagnostyce.
- Obraz commissioning: polecenia `led <r> <g> <b>` / `led off` i `beep [ms] [Hz]`.
- Kconfig: `GC_LED_GPIO`, `GC_LED_ORDER_GRB`, `GC_BUZZER_FREQ_HZ`.
- Testy: `tests/test_signals.cpp` (13 przypadków).
- Bramka wydań: od 0.3.0 także HIL-24 (dioda) i HIL-25 (brzęczyk).

### Dodano (serwer)
- `server/backend` (FastAPI, SQLite), `server/frontend` (React, TypeScript, Tailwind, komponenty shadcn/ui, ECharts, PWA, PL/EN), `compose.yaml`, `compose.traefik.yaml`, Mosquitto z ACL, profil symulatora, `scripts/run-server.sh`, `docs/SERVER.md`, `shared/protocol/*.schema.json`.
- Testy: pytest backendu, `tests/integration/test_server_sim.py` (E2E i awarie z dwoma symulatorami).

### Zmieniono
- CMake ponownie konfiguruje projekt po zmianie `VERSION` (wcześniej przyrostowy build zachowywał starą wersję).
- Mosquitto w compose (`mqtt`, `sim-mqtt`) działa od startu jako użytkownik `mosquitto` (uid 1883) bez capabilities; plik haseł brokera: `/mosquitto/config/passwd` (wolumen `mqttconf`).

### Dodano (licencja i dokumentacja)
- Licencja **Apache-2.0** (`LICENSE`, `REUSE.toml`; cJSON pozostaje na MIT) — ADR-029.
- Nowe README z opisem funkcji, zrzutami ekranu z symulatora, diagramem architektury i szybkim startem; indeks `docs/README.md`; `SECURITY.md`; `CONTRIBUTING.md`.
- Raport audytu przeniesiony do `docs/AUDIT_REPORT.md`, notatki wydania 0.2.0 do `docs/releases/0.2.0.md`, prompty agenta i opis pracy z Claude Code do `docs/development/`. `DEPLOYMENT.md` przepisany jako instrukcja dla użytkownika.

### Dodano (praca z Claude Code)
- Skille projektu w `.claude/skills/`: `gc-map`, `gc-verify`, `gc-ship`, `gc-firmware-feature`, `gc-ui-check`, `gc-lan-redeploy`. Mają gotowe skrypty:
  - planer testów według zmienionych obszarów (mapowanie z CI);
  - monitory PR i `master`;
  - skan zmian przed commitem pod kątem adresu LAN i tokenów;
  - symulator do testów REST;
  - środowisko demo i scenariusze Playwright;
  - przebudowa kontenera.
- Opis: `docs/development/AI_WORKFLOW.md`. `scripts/lint.sh` obejmuje skrypty skilli (ruff, shellcheck).

### Dodano (CI/CD)
- GitHub Actions: `ci.yml` (testy hosta Debug/ASan+UBSan/TSan, integracja MQTT, pytest, vitest, build firmware, analiza statyczna, gitleaks, osv-scanner, dependency review, obrazy Docker ze smoke testem i skanem, publikacja do GHCR po merge'u do `master`), `codeql.yml`, `security.yml`, `release.yml` (pre-release z tagów z binariami, manifestem, `SHA256SUMS`, paczkami, atestacjami), `pages.yml` (instalator ESP Web Tools), `promote-release.yml` (wersja stabilna tylko po raporcie HIL), Dependabot. Dokumentacja: `docs/CI_CD.md`, ADR-028.
- Skrypty: `scripts/setup-dev.sh`, `scripts/lint.sh`, `scripts/security-scan.sh`, `scripts/package_release.py`, `scripts/build_installer.py`, `scripts/ci/*`; `scripts/test.sh --only <etapy>` i `GC_TEST_STRICT=1`; konfiguracje `ruff.toml`, `.clang-tidy`, `.github/zizmor.yml`; blokady narzędzi z hashami (`tools/ci`, `tools/host`).
- Testy UI serwera (vitest): kompletność tłumaczeń (w tym wszystkie kody błędów backendu), formatowanie, klient API.

### Zmieniono (panel serwera — odświeżenie UI/UX)
- Nowy system wizualny (`server/frontend/DESIGN.md`).
  - Tokeny kolorów jasnych i ciemnych z osobnym kolorem „trwa podlewanie” (`water`).
  - Czcionka Plus Jakarta Sans hostowana lokalnie (OFL-1.1, działa offline i w CSP).
  - Większe cele dotykowe, `prefers-reduced-motion`, ikony SVG zamiast emoji.
- Nawigacja.
  - Menu boczne w grupach (Przegląd / Dane / System) z licznikiem alarmów i stopką użytkownika (motyw, język, wylogowanie).
  - Nagłówek ze wskaźnikiem połączenia na żywo.
  - Na telefonie dolny pasek z „Więcej”, które otwiera arkusz z pozostałymi stronami i ustawieniami.
- Pulpit.
  - Kafelki KPI: sterowniki online, podlewanie teraz, aktywne alarmy, najbliższy start.
  - Karty sterowników z nazwą podlewanej sekcji, odliczaniem, paskiem postępu (tylko gdy znany jest planowany czas), sekcjami i najbliższym startem.
  - Puste stany z ikonami.
- Sterownik.
  - Nagłówek z odznakami i akcjami.
  - Karta stanu z dużym odliczaniem i przyciskiem STOP; tryb pracy i szczegóły połączenia osobno.
  - Czas ręcznego startu sekcji podawany w **minutach** (wcześniej sekundy bez jednostki).
  - Podpisany przycisk zatrzymania sekcji.
- Statystyki.
  - Dwa wykresy jednoosiowe (minuty, woda) zamiast jednego.
  - Puste dni i miesiące jako zera, cienkie słupki.
  - Kolory zwalidowane pod kątem daltonizmu i kontrastu w obu motywach.
  - Wykres przełącza się z motywem bez przeładowania.
- Historia: przetłumaczone typy zdarzeń i źródła z kolorową kropką kategorii.
- Kalendarz: wykonane cykle pokazują nazwę sekcji zamiast `#1`, wyróżniony dzisiejszy dzień.
- Logowanie: odświeżony ekran z marką.
- Naprawiono licznik alarmów w menu: po zmianie magazynu urządzeń na `Map` zawsze pokazywał 0.
- Naprawiono przewijanie w poziomie całej strony na telefonie (historia, kalendarz): szerokie tabele przewijają się teraz wewnątrz karty.
- `GC_DEV_API` dla serwera deweloperskiego Vite (proxy API na inny host).
- Logo (kafelek marki z panelu) na początku README: `docs/images/logo.svg`, ikona kropel z Lucide (ISC).
- Ikony aplikacji (PWA, favicon, ekran główny telefonu) z nowym logo.
  - Osobna ikona `maskable` i `apple-touch-icon` jako pełny kwadrat: system sam przycina rogi, więc bez podwójnych zaokrągleń i czarnych narożników.
  - Kolor motywu i tła ekranu startowego z nowej palety; pamięć podręczna powłoki `gc-shell-v3`.
- Nowe zrzuty serwera w README (symulator, dane demonstracyjne w statystykach).
- Naprawiono: Vite wbudowywał najmniejszy podzbiór czcionki (cyrylica, 1.7 KB) jako `data:` URI, a CSP serwera (`font-src 'self'`) go blokowała, co dawało błędy w konsoli. Czcionki nie są już wbudowywane. Nowa kontrola w CI: `scripts/ci/check_ui_csp.py` (zbudowane UI bez czcionek i skryptów `data:` i bez skryptów inline).
- Koszt w statystykach zawsze z dwoma miejscami po przecinku (`money()`).
- Przyciski trybu pracy zawijają się w wąskiej karcie.

### Zmieniono (CI/CD)
- UI serwera: tłumaczenia PL/EN 35 kodów błędów backendu (wcześniej wyświetlany surowy kod).
- Obraz serwera instaluje aktualizacje bezpieczeństwa Debiana (OpenSSL, glibc, …) wydane po obrazie bazowym.
- Serwer: walidacja szerokości/długości geograficznej i limitu rozmiaru polecenia bez `assert` (działa także z `python -O`).
- Symulator: ścisła walidacja liczb w argumentach (`--port`, `--outputs`, `--inputs`).

### Naprawiono
- Serwer w obrazie Docker kończył się błędem przy starcie (wyszukiwanie `VERSION` zakładało układ repozytorium).
- Mosquitto z `cap_drop: ALL` nie startował (próba `chown` i zrzucenia uprawnień roota).

### Bezpieczeństwo (audyt 0.3.0-dev, [raport](docs/AUDIT_0.3.0-dev.md))
- Firmware: token API nie może już zmieniać wejść STOP/deszczu, zaworu głównego, limitów, sieci ani MQTT, ani resetować konfiguracji (`403 session_required`) — wcześniej serwer mógł odmapować wciśnięty STOP i włączyć sekcję albo przekierować MQTT i przejąć hasło brokera (A-1, A-2). Utrata zapisu hasła usuwa tokeny (A-5); `request_id` w MQTT sprawdzany jak w REST (A-10).
- Serwer: limit treści żądania liczony w bajtach także dla `chunked` (B-1), WebSocket zamykany po odebraniu dostępu (B-2), adres webhooka zamaskowany dla ról innych niż admin i usuwany z kopii bez sekretów (B-3), blokada logowania odporna na zalew fałszywych nazw i bez wycieku istnienia kont przez czas odpowiedzi (B-4, B-5), temat bazowy przypięty po przyjęciu sterownika i `cmd_result` akceptowany tylko od adresata (B-6), powiadomienia oznacza jako przeczytane operator (B-8), znaczniki czasu od sterownika i zakresy dat walidowane (B-9, C-1), `GC_ALLOWED_HOSTS` także dla WebSocket (B-10), kopie i przywracanie poza pętlą zdarzeń (B-12).
- Alerty CodeQL: obsługa plików UI (walidacja ścieżki przed dostępem do plików, bajt NUL nie daje 500), magazyn sterowników w UI jako `Map`, plik stanu symulatora tworzony od razu z prawami 0600.
- Wydania: bramka HIL wymaga od 0.3.0 także HIL-21…23, sprawdza wszystkie pobrane pliki wydania i obrazy w paczce zip oraz atestację z `release.yml` (A-3, A-4).
- Docker/dokumentacja: `mem_limit`/`pids_limit` serwera, `max_packet_size` w Mosquitto, poprawna instrukcja pliku hasła MQTT (uid 10001), `secrets/` w `.gitignore`, `GC_TRAEFIK_PROXY_IPS` zamiast zaufania `*` dla `X-Forwarded-For`.

## [0.2.0] — 2026-12-10 — UNVERIFIED_HARDWARE / READY_FOR_BENCH_TESTS

Wydanie po kompleksowym audycie v0.1.0 ([raport audytu](docs/AUDIT_REPORT.md), [notatki wydania](docs/releases/0.2.0.md)). Nadal bez jakiejkolwiek walidacji na fizycznym urządzeniu.

### Dodano
- Nieblokujący Modbus RTU: `AsyncModbusRelayDriver` + `ModbusWorker`; na urządzeniu osobne zadanie FreeRTOS `gc_modbus` z transportem UART RS485 (GPIO17/18), **tylko monitor — zapis wyjść zewnętrznych zablokowany w kodzie**, domyślnie wyłączony (`CONFIG_GC_MODBUS_ENABLE`). ADR-023.
- Alarm `output_driver_reset` (samoczynny reset ekspandera wyjść), licznik `alloc_failures`, liczniki MQTT `rejected_rate`, `outbox_full`, `enqueue_failed`.
- Commissioning: `reset_test <n> restart_raw` (reset bez handlera wyłączającego przekaźniki — miarodajny HIL-04/05).
- `dist/<wersja>/THIRD_PARTY_NOTICES.md` z tekstami licencji z przypiętego toolchaina.

### Zmieniono (bezpieczeństwo)
- STOP anuluje polecenia zakolejkowane przed nim (`cancelled_by_stop`); polecenie po timeoucie wywołującego nigdy nie wykona się później.
- Aktywne lub nieczytelne wejście STOP zatrzymuje pracę w trakcie podlewania; nieczytelny czujnik deszczu pomija starty z harmonogramu.
- OFF potwierdzany odczytem zwrotnym (UNKNOWN, gdy kanał nadal ON); zapis OFF ponawiany raz po błędzie I2C.
- Nadzór zaworu głównego bez sekcji liczy czas tylko przy włączonym zaworze.
- Sekcja na wyjściu zdalnym wymaga zaworu głównego na wyjściu lokalnym; kolejny start dopiero po potwierdzeniu poprzedniego polecenia zdalnego.
- Home Assistant pokazuje `unknown` zamiast `off` dla sekcji z nieznanym stanem wyjścia.
- RTC PCF85063: czas ważny tylko ze znacznikiem, działającym oscylatorem i poprawnym BCD; zapis z zatrzymaniem zegara; CAP_SEL konfigurowalny.
- Harmonogram: limit cyklu liczony po korekcie % z przerwami i zaworem głównym; poprawny eksport stanu deduplikacji po przepełnieniu pierścienia; stan DST z ostatniego przejścia (także z sąsiednich lat).
- Ładowanie konfiguracji przy starcie: rewizja domyślnej konfiguracji kontynuuje numerację po uszkodzonym zapisie.

### Zmieniono (API, MQTT, WWW)
- API: wymagany `Content-Type: application/json` (415), kontrola `Host` (DNS rebinding) i `Origin` (403), limit body sprawdzany przed odczytem, JSON maks. 4096 wartości / głębokość 16 / bez NUL, `PUT config` objęty limitem częstotliwości, historia `limit` 1–100.
- MQTT: ścisłe payloady bez JSON, klucz deduplikacji zawiera typ i obiekt, limit 5 poleceń/s (STOP bez limitu), blokada mostu zwalniana na czas oczekiwania na silnik, pełny outbox nie gubi wiadomości.
- WWW: jeden timer odliczania, odpytywanie bez nakładania się żądań (1 s przy podlewaniu, 3 s w spoczynku), przyciski nie są przebudowywane co sekundę, historia przyrostowa (maks. 1000 wierszy), kontrola struktury importowanej konfiguracji.

### Zmieniono (urządzenie)
- Stos zadania main 8 KB, watchpoint końca stosu; priorytet zadania silnika 16 (powyżej odbioru W5500).
- Obraz OTA potwierdzany tylko przy sprawnym ekspanderze, żywej pętli silnika i trybie ≠ FAULT.
- Mniejsze szczyty sterty: zwalnianie drzewa JSON przed zapisem, metadane slotów konfiguracji w RAM.

## [0.1.0] — 2026-12-10 — UNVERIFIED_HARDWARE / READY_FOR_BENCH_TESTS

### Dodano
- Przenośny rdzeń C++17 (`gc_core`): silnik z jednym właścicielem stanu, ograniczona kolejka poleceń z priorytetowym STOP, `SafeOutputs` (jedna sekcja, break-before-make, twardy limit ON, UNKNOWN), scheduler (Europe/Warsaw, DST, brak catch-up, deduplikacja), konfiguracja JSON z walidacją i zapisem A/B z CRC, alarmy z zatrzaskiem.
- REST API v1 z uwierzytelnianiem (kod setup z konsoli, PBKDF2, tokeny Bearer, rate limit) — docs/API.md.
- Most MQTT / Home Assistant Discovery (przyciski + number, bez `switch`; odrzucanie retained, DUP, okna po połączeniu, przeterminowanych poleceń; LWT) — docs/MQTT.md.
- Panel WWW (vanilla JS, PL/EN, ścisłe CSP) osadzony w firmware jako gzip.
- Firmware ESP32-S3 (ESP-IDF v5.5.6): TCA9554 z bezpieczną inicjalizacją i readbackiem, DI, PCF85063, W5500 (DHCP/statyczny), SNTP, esp_http_server, esp-mqtt, NVS, rollback aplikacji, TWDT.
- Osobny obraz commissioning (zawsze rozbrojony, REPL na konsoli USB, `relay_pulse`, `reset_test`).
- Symulator na localhost (ten sam rdzeń, API i UI; 8–32 wyjść; wstrzykiwanie awarii; podróże w czasie; trwałe dane w `sim-data/`).
- P1: trwała historia zdarzeń w partycji `history` (log z CRC odporny na zanik zasilania), czujnik deszczu, wejście STOP, Modbus RTU master + sterownik Waveshare Modbus RTU Relay (V3) — tylko rdzeń i symulator (`--modbus`).
- Skrypty `setup-toolchain.sh`, `build.sh` (artefakty `dist/` z manifestem i SHA256), `test.sh`, `run-simulator.sh`, `mqtt-test-broker.sh`; test E2E MQTT z izolowanym brokerem amqtt.

### Znane ograniczenia
- Brak jakiejkolwiek walidacji sprzętowej; patrz docs/HARDWARE_VALIDATION.md i docs/STATUS.md (ryzyka).
- Niezaimplementowane: Modbus na urządzeniu (transport RS485, asynchroniczny worker), przepływomierz, microSD, OTA przez WWW, Wi-Fi, TLS.
