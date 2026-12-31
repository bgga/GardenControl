# Walidacja sprzętu — Waveshare ESP32-S3-ETH-8DI-8RO (bez PoE, RS485)

Status: **bramka HIL zaliczona dla 0.4.0** (2026-12-13, raport [`hil-reports/0.4.0.json`](hil-reports/0.4.0.json),
wydanie stabilne), **0.4.1** (2026-12-14, raport [`hil-reports/0.4.1.json`](hil-reports/0.4.1.json) — wyniki
przeniesione z 0.4.0, obraz sterownika sprawdzony na płytce; wydanie stabilne od 2026-12-14), **0.5.0** (2026-12-19,
raport [`hil-reports/0.5.0.json`](hil-reports/0.5.0.json) — HIL-28…33 na wersjach 0.5.0-rc, obraz sterownika sprawdzony na
płytce; wydanie stabilne) i **0.6.0** (2026-12-27, raport [`hil-reports/0.6.0.json`](hil-reports/0.6.0.json) — HIL-34…39 na wersjach 0.6.0-rc,
część punktów niewykonana (ADR-062), obraz sterownika sprawdzony na płytce; wydanie stabilne), wszystkie testy bez obciążeń — próba z wodą jeszcze się nie odbyła. Nowe wydania są UNVERIFIED_HARDWARE do własnego raportu. Płytka jest dostępna od 2026-12-12, podłączona przez USB do komputera
właściciela z Windows 11 (nie do serwera z repozytorium). Rozdziały 1–3 pochodzą z dokumentacji i kodu producenta. Wyniki
z płytki są wyłącznie w rozdz. 4 i 5, każdy z datą i dowodem.

## 1. Źródła przeanalizowane (2026-12-10)

| ID | Źródło | Wersja / identyfikator | Uwagi |
|---|---|---|---|
| S1 | https://www.waveshare.com/wiki/ESP32-S3-ETH-8DI-8RO | MediaWiki `oldid=111306` | tabele pinów, opis zasobów, FAQ (TCA9554 = 0x20) |
| S2 | https://www.waveshare.com/esp32-s3-eth-8di-8ro.htm | pobrane 2026-12-10 | moduł domyślny ESP32-S3-WROOM-1U-N16R8, „16MB Flash and 8MB PSRAM”, „customizable for other modules” |
| S3 | https://devices.esphome.io/devices/waveshare-esp32-s3-eth-8di-8ro/ | pobrane 2026-12-10 | przykładowy YAML (mapowanie referencyjne, nie dokument producenta) |
| S4 | https://files.waveshare.com/wiki/ESP32-S3-ETH-8DI-8RO/ESP32-S3-POE-ETH-8DI-8RO-Demo.zip | SHA256 `15dc5f074ca224555505155848b37c05d7bc51f00466e1badd57a33f35381d7d` | kod Arduino producenta (MAIN_ALL): `WS_TCA9554PWR.*`, `WS_ETH.h`, `WS_SD.*`, `WS_PCF85063.*`, `WS_DIN.*`, `WS_RS485.*` |
| S5 | Diagram blokowy z wiki `ESP32-S3-ETH-8DI-8RO-logic-EN(1).jpg` | pobrane 2026-12-10 | TCA9554 → transoptory → przekaźniki; DI przez dwukierunkowe transoptory; RS485 przez izolację cyfrową |
| S6 | Schemat PCB | **niedostępny** | wiki nie zawiera linku do schematu; typowe ścieżki `files.waveshare.com/.../*Schematic*.pdf` zwracają 404. Do uzyskania od producenta lub z płytki |

Materiały pobrane w sesji przechowywane były tylko w katalogu tymczasowym; do repozytorium nie dołączono kodu producenta (licencja nieustalona).

## 2. Profil pinów — stan wiedzy

| Funkcja | Wartość w firmware | Źródła zgodne | Rozbieżności / niepewność | Do sprawdzenia na stole (HIL) |
|---|---|---|---|---|
| Moduł | wg źródeł ESP32-S3-WROOM-1U-N16R8; firmware: flash 16 MB **DIO** 80 MHz; PSRAM wyłączony do 0.3.x (ADR-016), od 0.4.0 włączony (octal 80 MHz, ADR-033) | S2, S3 | S2: „customizable for other modules” | odczyt 2026-12-12: układ z PSRAM 8 MB w obudowie, flash 16 MB (HIL-01); oznaczenie na module — do odczytania |
| Przekaźniki 1–8 | TCA9554 @0x20, bity P0–P7 = przekaźnik 1–8, **aktywny stan wysoki** | S1 (EXIO1–8), S3 (`inverted: false`), S4 (ALL_ON = high) | brak schematu toru transoptor/tranzystor | polaryzacja i stan przy power-on/reset/bootloaderze/brownout/awarii I2C dla każdego kanału |
| Inicjalizacja TCA9554 | OUTPUT=0x00 → POLARITY=0x00 → CONFIG=0x00, odczyt kontrolny wszystkich trzech | S4 `TCA9554PWR_Init()`: `Set_EXIOS(0)` przed `Mode_EXIOS(0)` | po power-on TCA9554 ma piny jako wejścia z wewnętrznymi podciągnięciami (dane katalogowe TI) — czy to wystarcza do wysterowania transoptora, nieznane | stan styków w oknie od podania zasilania do inicjalizacji firmware; czas tego okna |
| Reset TCA9554 | brak linii reset z MCU (TCA9554 nie ma pinu RESET) | S4 brak obsługi resetu | **ekspander zachowuje stan wyjść podczas resetu MCU** (watchdog, panic, esp_restart, bootloader) | zmierzyć, jak długo przekaźnik pozostaje ON po resecie MCU w trakcie pracy |
| I2C | SDA GPIO42, SCL GPIO41, 100 kHz | S1, S3, S5 | 2026-12-12: na magistrali odpowiada też **0x53** — urządzenie nieopisane w S1/S2, nieznane | przebieg/pull-upy; odporność na zakłócenia od przekaźników; co jest pod 0x53 |
| RTC | PCF85063ATL @0x51, INT GPIO40 | S1 (INT GPIO40), S3, S4 | S4 liczy rok od 1970 (niestandardowo) i nie ustawia CAP_SEL; firmware GardenControl (v0.2.0) liczy od 2000, uznaje czas za ważny tylko ze znacznikiem 0xA5 w RAM_byte (0x03), przy STOP=0, trybie 24 h, OS=0 i poprawnym BCD, w latach 2025–2099; ustawia CAP_SEL = 12,5 pF (`CONFIG_GC_PCF85063_CAP_12P5`, do potwierdzenia z kwarcem na płytce). Czas zapisany kodem producenta będzie przez GardenControl odrzucony do synchronizacji SNTP | flaga OS, podtrzymanie bateryjne, dryft przy CAP_SEL 7 pF vs 12,5 pF |
| DI1–DI8 | GPIO4–GPIO11, pull-up, aktywne niskie (odwrócone) | S1, S3 (`INPUT_PULLUP`, `inverted: true`), S4 | parametry izolacji (napięcia, prąd, max częstotliwość) nieznane | poziomy, NPN/PNP, czas reakcji; max częstotliwość dla przepływomierza do 400 Hz — HIL-40 |
| W5500 | SPI2: SCLK15, MOSI13, MISO14, CS16, INT12, **RST GPIO39** | S1, S3, S5 (bez RST); **RST tylko S4** (`ETH_PHY_RST 39`) | GPIO39 nie występuje w tabelach wiki; przyjęto za S4 | czy GPIO39 jest podłączony do RST W5500; DHCP, link down/up |
| RS485 | UART1 TX GPIO17, RX GPIO18, auto-kierunek (brak pinu DE; `CONFIG_GC_RS485_DE_GPIO=-1`) | S1, S3, S4, S5 | prędkość w S4: 9600 8N1; w S3: 38400 8E1 (to parametry modułu podrzędnego); nieznane, czy transceiver zwraca echo własnej transmisji (od 0.6.0 firmware wykrywa echo i je pomija, pole `echo` w `GET rs485`) | kierunek, echo, terminacja 120R (zworka), bias |
| microSD/TF | SDMMC 1-bit: CLK GPIO48, CMD GPIO47, D0 GPIO45; D1–D3 NC | S4 (`SD_MMC.setPins(48,47,45)`), S5 | S1 opisuje jako „MISO/MOSI/SCLK, CS=NC” (nazwy SPI); **GPIO45 to pin strapping VDD_SPI** | wpływ karty/podciągnięcia na GPIO45 przy starcie; P1 — domyślnie wyłączone |
| LED RGB | WS2812 GPIO38 | S1, S3, S4 | nota katalogowa WS2812: GRB; **na płytce RGB** (HIL-24, 2026-12-13), `CONFIG_GC_LED_ORDER_GRB=n` | od 0.3.0 wskaźnik stanu (ADR-030); kolory, jasność i kolejność — HIL-24, kolory trybów od 0.5.0 (ADR-045) — HIL-32 |
| Buzzer | GPIO46 (LEDC PWM) | S1, S3, S4 | **GPIO46 to pin strapping**; ton zależy od częstotliwości PWM (najlepiej 4000 Hz, HIL-25 2026-12-13) | firmware ustawia LOW przy inicjalizacji; od 0.3.0 sygnały (PWM 50 %, `CONFIG_GC_BUZZER_FREQ_HZ` = 4000) |
| BOOT | GPIO0 | S1, S3 | strapping | nieużywany przez firmware |
| Zasilanie | 7–36 V DC zacisk lub 5 V USB-C | S1, S2, S3 („either … or”) | jednoczesne zasilanie USB + zacisk: brak informacji | nie łączyć obu źródeł bez potwierdzenia |
| Przekaźniki — styki | 1NO 1NC, ≤10 A 250 VAC / 30 VDC | S1, S2 | parametry dla obciążenia indukcyjnego AC nieznane | dobór RC/warystora dla 24 VAC |

## 3. Konsekwencje dla firmware (zaimplementowane zabezpieczenia programowe)

1. `app_main` → `board_early_init()` jako pierwszą czynność ustawia buzzer (GPIO46) na LOW, inicjalizuje I2C i zapisuje TCA9554: OUTPUT=0x00, POLARITY=0x00, następnie CONFIG=0x00, potem odczytuje rejestry kontrolnie (readback). Po wykryciu resetu ekspandera (POR — CONFIG wraca do 0xFF) sterownik ponawia pełną inicjalizację. Jeżeli zapis/odczyt się nie powiedzie — stan wyjść `UNKNOWN`, alarm krytyczny, system pozostaje rozbrojony i ponawia próbę wyłączenia.
2. Zarejestrowany `esp_register_shutdown_handler` próbuje wyzerować OUTPUT przed `esp_restart()` (best effort; nie działa przy panic/watchdog/brownout). Dlatego tryb `reset_test … restart` mierzy tylko zachowanie z tym handlerem; rzeczywiste okno resetu (sprzętowy reset, panic, WDT, brownout) mierzą tryby `restart_raw`, `panic`, `wdt` i przycisk EN.
3. Task watchdog obejmuje zadanie silnika; panic → restart → ponowna bezpieczna inicjalizacja.
4. Odczyt rejestru OUTPUT/INPUT ekspandera to tylko potwierdzenie logiczne, nie potwierdzenie fizycznych styków. Interfejs nigdy nie przedstawia go jako pomiaru.
6. Dioda stanu i brzęczyk (od 0.3.0, ADR-030) są tylko informacyjne. `board_early_init()` gasi diodę zaraz po bezpiecznej inicjalizacji przekaźników (WS2812 zachowuje ostatni kolor przez reset MCU, więc bez tego po restarcie mogłaby dalej pokazywać „podlewanie”) i trzyma brzęczyk w ciszy. Zadanie sygnalizacji (priorytet 2, poza task watchdog) czyta tylko migawkę stanu i dziennik zdarzeń — nie może opóźnić STOP ani przełączania wyjść; błąd RMT/LEDC jest tylko zliczany w `diagnostics.hardware.signal_errors`.
7. Po zaniku zasilania (od 0.5.0, ADR-040, opcje domyślnie wyłączone): sterownik może wrócić do trybu sprzed resetu i dokończyć przerwane podlewanie. Przyczyny resetu z `esp_reset_reason()`: tylko `poweron` i `brownout`; ESP32-S3 zgłasza jako `poweron` także przycisk RESET (EN), czego nie da się odróżnić (sesja stołowa 2). Postęp podlewania jest zapisywany w NVS co 30 s i przy każdej zmianie; czas przerwy liczony z RTC (z baterią) albo SNTP — bez czasu wznowienie czeka. Walidacja: HIL-28.
8. Szybki test sekcji (od 0.5.0, ADR-041) przełącza sekcje bez przerwy `gap_s`: zapis OFF poprzedniej, odczyt rejestru, zapis ON następnej w jednym kroku silnika (kilka ms na I2C) — styki przekaźników przełączają się praktycznie jednocześnie, ale nigdy nie są włączone dwie sekcje naraz w rejestrze. Liczniki eksploatacyjne (ADR-043) w NVS (`op_counters`) zapisywane najwyżej raz na minutę. Walidacja: HIL-29, HIL-30.
9. MQTT (od 0.5.0, ADR-044): esp-mqtt wysyła z kolejki jedną wiadomość na przebieg pętli i czeka na dane z brokera do `CONFIG_MQTT_POLL_READ_TIMEOUT_MS`. Przy domyślnej 1 s sterownik wysyłał około jednej wiadomości QoS 0 na sekundę, a w trakcie podlewania stan idzie co sekundę — kolejka rosła, a esp-mqtt po cichu usuwał wiadomości starsze niż 30 s (na płytce 2026-12-15: zdarzenia programu docierały do serwera po 25–30 s, utracony stan `running:false` programu zostawił w serwerze „pracuje”). Teraz 20 ms, usunięcia są zgłaszane (`MQTT_EVENT_DELETED`) i mostek wysyła stan ponownie; stany sekcji i programów idą też co 5 min bez zmiany. Sprawdzenie: HIL-31.
5. Okno „przekaźnik zachowuje stan podczas resetu MCU” jest **ryzykiem sprzętowym niemożliwym do usunięcia programowo**. Potwierdzone na płytce 2026-12-13 (HIL-04, HIL-05, HIL-07): po zwykłym resecie przekaźnik wyłącza się po starcie firmware, w trybie pobierania i przy awarii I2C zostaje włączony. Przy instalacji wodnej niezależne odcięcie jest obowiązkowe (zawór główny NC / wyłącznik zasilania 24 VAC, ADR-031).

## 4. Checklista HIL

Stan kolumny „Wynik”: `not-run`, `partial` (wykonana część metody, opis w rozdz. 5), `pass`, `fail`.

Obrazy do HIL: wydanie GitHub (pre-release) lub lokalne `dist/<wersja>/`; instalacja przez `FLASHING.md` (esptool) albo instalator ESP Web Tools (GitHub Pages, `docs/CI_CD.md` rozdz. 5). Po zaliczeniu: raport `docs/hil-reports/<wersja>.json` (SHA-256 testowanych obrazów) i ręczny workflow *Promote release* — dopiero wtedy wersja staje się stabilna.

| ID | Test | Metoda | Oczekiwane | Wynik | Data |
|---|---|---|---|---|---|
| HIL-01 | Identyfikacja: model, rewizja PCB, moduł, flash ID, PSRAM | oględziny, `esptool chip-id`, `flash-id` | N16R8, 16 MB | pass — moduł ESP32-S3-WROOM-1U (antena U.FL), napis PCB „ESP32-S3-POE-ETH-8DI-8RO” bez nadrukowanej rewizji, moduł PoE niewlutowany; układ, PSRAM i flash zgodne z N16R8 (rozdz. 5) | 2026-12-13 |
| HIL-02 | Backup fabrycznej flash (jeżeli dozwolone) | `esptool read-flash` po potwierdzeniu rozmiaru | plik + SHA256 prywatnie | pass — 2 odczyty po 16 777 216 B, ten sam SHA-256 | 2026-12-12 |
| HIL-03 | Stan 8 przekaźników po podaniu zasilania (fabryczny firmware i commissioning) | miernik ciągłości COM–NO, bez obciążeń | wszystkie OFF | pass — obraz sterownika: miernik ciągłości COM–NO rozwarty przez cały start po podaniu zasilania; commissioning: brak kliknięć, rejestry 0x00; fabryczny firmware nie obserwowany | 2026-12-13 |
| HIL-04 | Stan przekaźników w bootloaderze (BOOT+RESET) przy wcześniej załączonym kanale | commissioning: `relay_pulse` nie wystarcza (wyłącza po czasie) — użyć `reset_test <n> restart_raw CONFIRM` z przytrzymanym BOOT **oraz** osobno: kanał ON przez `reset_test`, następnie przytrzymać BOOT i nacisnąć EN (reset sprzętowy, shutdown handler nie działa). Tryb `restart` (z handlerem) **nie** jest miarodajny — dałby fałszywe PASS | opisać faktyczny stan i czas dla każdego wariantu | **fail (ryzyko HW-1 potwierdzone)** — K1 załączony przez cały postój w trybie pobierania; wyłącza się dopiero po normalnym starcie — **przyjęte ograniczenie (ADR-035)**: w raporcie `ACCEPTED`, warunek: niezależne odcięcie zasilania zaworów | 2026-12-13 |
| HIL-05 | Reset MCU / watchdog / panic przy załączonym kanale | commissioning `reset_test <n> restart_raw\|panic\|wdt CONFIRM` (wdt ≈ 5 s TWDT), po starcie `relays` i `info`; dla `panic`/`wdt` zmierzyć osobno czas zapisu core dump do flash (styki pozostają ON przez cały ten czas) | OFF po inicjalizacji; zmierzyć czas ON po resecie (oscyloskop/miernik na COM–NO) | pass — `restart_raw`, `panic`, `wdt`, RESET: K1 wyłącza się po starcie firmware (RESET: „praktycznie od razu”, `wdt`: około 6 s od załączenia, zgodnie z logiem); pomiar stoperem i słuchem | 2026-12-13 |
| HIL-06 | Brownout zasilania | regulowany zasilacz, bez wody | opisać | pass — zasilacz regulowany na zaciskach, USB odłączone: 12 V 100 mA (z K1 140 mA); spadek z K1 załączonym: praca do 4,5 V, poniżej K1 wyłączony, reset `brownout`, bez terkotania; start ponownie przy 4,5 V rozbrojony, K1 wyłączony, `torn_records` 0; 4,5 V stabilnie z przełączaniem K1; krótkie zaniki 0,5 s i 3 s: start rozbrojony, K1 wyłączony, sekcja nie wznowiona; 24 V stabilnie, bez grzania (rozdz. 5) | 2026-12-13 |
| HIL-07 | Awaria I2C (odczyt błędów) | wyłącznie programowa symulacja / bezpieczna metoda, bez zwarć; commissioning `i2c_fault <n> <ms> CONFIRM` (od `f08bd23`); obraz sterownika: obraz testowy `scripts/build-bench.sh` (ADR-036), System → „Test awarii I2C” przy włączonej sekcji (zestyk bez zaworu) | alarm, UNKNOWN | pass — commissioning: błędy zamiast fałszywego OFF, odzyskanie OK; obraz testowy 0.4.0-rc.1-bench: bezczynny → ostrzeżenie `readback_failed` bez FAULT; w trakcie sekcji → `readback_failed_while_on`, `output_unknown`, FAULT, sekcja zatrzymana; przekaźnik trzymany do końca awarii (ekspander bez I2C), potem wyłączony, `outputs_recovered`; po potwierdzeniu rozbrojony (rozdz. 5) | 2026-12-13 |
| HIL-08 | Każdy przekaźnik 1–8: polaryzacja i mapowanie | commissioning `relay_pulse <n> 1000` | właściwy kanał, aktywny high | pass — K1–K8: bit ekspandera zgodny z kanałem, właściwy przekaźnik przełącza (obserwacja właściciela) | 2026-12-13 |
| HIL-09 | DI1–DI8 polaryzacja i debounce | źródło sygnału zgodne ze specyfikacją izolacji | zmiana stanu w UI/konsoli | pass — DI1–DI8 do DGND: właściwe wejście aktywne; krótkie zwarcie odfiltrowane (debounce); wejście `rain` aktywne = „mokro”, start programu z harmonogramu w trybie automatycznym pominięty; start ręczny dozwolony (SAFETY.md) | 2026-12-13 |
| HIL-10 | W5500: DHCP, odłączenie kabla, RST GPIO39 | commissioning `eth` | IP, link down/up | pass — DHCP, link down i link up z ponownym DHCP działają; ciągłość miernikiem (bez zasilania): nóżka 37 (RSTn) W5500 połączona z ESP32 (IO39) | 2026-12-13 |
| HIL-11 | RTC: odczyt, zapis, podtrzymanie bateryjne, flaga OS, znacznik, CAP_SEL | commissioning `rtc`, `rtc set <unix>`; odłączenie zasilania na ≥ 1 h; porównanie dryftu z SNTP po 24 h; sprawdzić, że czas ustawiony fabrycznym firmware jest odrzucany (brak znacznika) | czas zachowany po zaniku zasilania, dryft < 2 s/dobę | pass (zamknięty decyzją właściciela) — odczyt i zapis działają; bez baterii czas po zaniku zasilania odrzucany (`rtc_valid_at_boot` false), czas z SNTP; podtrzymanie bateryjne i dryft nie sprawdzone | 2026-12-13 |
| HIL-12 | Latencja STOP pod obciążeniem HTTP/MQTT | log czasu engine + pomiar styków | ≤250 ms (cel software) | pass (programowo) — obciążenie HTTP około 66 zapytań/s: STOP z panelu 6 ms (silnik < 1 ms), DI1 i HA bez zauważalnego opóźnienia; czas styków nie mierzony | 2026-12-13 |
| HIL-13 | RS485 z rzeczywistym modułem Modbus RTU Relay — obraz z `CONFIG_GC_MODBUS_ENABLE=y` (monitor, zapisy zablokowane) | 1) echo: czy odbiornik widzi własną ramkę (`modbus.worker[].crc_errors`/`timeouts` w `diagnostics`; od 0.6.0 echo jest wykrywane i pomijane samo); 2) odczyt wersji 0x8000 i adresu 0x4000 **przed** jakimkolwiek zapisem; 3) timeout pierwszego bajtu vs prędkość (9600 i docelowa); 4) odpięcie A/B, restart MCU, zanik zasilania modułu — stan przekaźników po każdym zdarzeniu. Zapisy (przełączanie bez obciążenia) dopiero po osobnej zmianie kodu odblokowującej wyjścia (ADR-023) | zachowanie opisane; bez potwierdzonego odcięcia wody moduł nie steruje zaworami | poza zakresem wersji stabilnej od 0.4.0 (ADR-035), obrazy wydania bez Modbus; nie wykonano | 2026-12-13 |
| HIL-14 | microSD obecność/wyjęcie, GPIO45 strapping | P1 | — | pass (start) — z kartą: wielokrotny start (RESET, zasilanie) i wyjęcie w trakcie pracy bez wpływu; strapping `boot:0x1b` zamiast `0x1a`; obsługa karty niezaimplementowana (P1) | 2026-12-13 |
| HIL-15 | Buzzer/LED przy starcie i po resecie (GPIO46 strapping; WS2812 zachowuje kolor przez reset MCU) | obserwacja przy włączeniu zasilania i po `reset_test`/`reboot`; normalny start (nie tryb pobierania) | brak dźwięku; dioda gaśnie najpóźniej po inicjalizacji przekaźników | pass — commissioning 0.3.0-dev: przy RESET i podłączeniu USB brak dźwięku i błysku; dioda zapalona przed RESET gaśnie po starcie | 2026-12-13 |
| HIL-16 | Wpływ kasowania flash (historia, NVS) na latencję STOP i TWDT | obraz sterownika, generowanie zdarzeń (np. arm/disarm w pętli) + STOP; `diagnostics.last_stop_latency_ms`, log | STOP ≤ 250 ms, brak resetów TWDT | pass — około 1100 zdarzeń w 3 min (arm/disarm), STOP około 4 ms, bez resetu, historia bez strat; MQTT z przeciwciśnieniem (rozdz. 5) | 2026-12-13 |
| HIL-17 | Obraz sterownika: kod setup na konsoli USB, panel WWW, logowanie, konfiguracja, restart → rozbrojony | przeglądarka w LAN, `GET /api/v1/diagnostics` | zgodnie z docs/API.md | pass — logowanie, konfiguracja zachowana po restarcie, start rozbrojony, sekcja 1 min, STOP; `GET diagnostics` odczytane, pola zgodne z docs/API.md | 2026-12-13 |
| HIL-18 | MQTT na urządzeniu wyłącznie z testowym brokerem | `scripts/mqtt-test-broker.sh` na komputerze w izolowanej sieci (wymaga bind na adresie LAN — osobna decyzja) | availability, discovery, odrzucenie retained, LWT po odłączeniu kabla | pass (zamknięty decyzją właściciela) — broker produkcyjny (decyzja właściciela): discovery, start K1 i STOP z HA, LWT po odłączeniu LAN, powrót po restarcie, wiadomość retained wysłana z HA bez skutku; licznik `rejected_retained` nie odczytany | 2026-12-13 |
| HIL-19 | Wejście DI z funkcją `stop` | przycisk/zestyk zgodny ze specyfikacją izolacji | STOP ALL, blokada uzbrojenia przy aktywnym wejściu | pass — STOP przy zwarciu, blokada uzbrojenia przy aktywnym wejściu, uzbrojenie po rozwarciu (DI1, zestyk bezpotencjałowy) | 2026-12-13 |
| HIL-20 | Trwała historia po zaniku zasilania | odłączenie zasilania w trakcie generowania zdarzeń | po starcie historia odczytywalna, `torn_records` ≤ 1 | pass — zanik zasilania w trakcie sekcji, `torn_records` 0 (jedna próba, bez obciążenia zdarzeniami) | 2026-12-13 |
| HIL-21 | Tokeny API (firmware 0.3.0-dev): utworzenie, użycie, odwołanie, unieważnienie po zmianie hasła, trwałość po restarcie (NVS); token nie zmienia wejść STOP/deszczu, zaworu głównego, limitów, sieci ani MQTT i nie resetuje konfiguracji (audyt A-1/A-2) | `POST/GET /api/v1/auth/tokens`, restart zasilania; `PUT config` z tokenem zmieniający funkcję wejścia STOP przy wciśniętym przycisku | token działa po restarcie; po zmianie hasła i odwołaniu — 401; w NVS brak jawnego tokenu; zmiana sekcji chronionej — `403 session_required`, sterownika nie da się uzbroić przy wciśniętym STOP | pass — token po RESET działa, po odwołaniu i po zmianie hasła 401, zmiana `inputs` tokenem → `403 session_required`; zrzut partycji NVS (`read_flash 0x9000 0x20000`): ani 16 znaków tokenu, ani hasło panelu nie występują jawnie | 2026-12-13 |
| HIL-22 | Protokół `proto` 1 z brokerem testowym i serwerem w izolowanej sieci: `meta`, `event`, `cmd_result`, `boot_id` po resecie, praca sterownika przy wyłączonym serwerze/brokerze | `scripts/mqtt-test-broker.sh` + `scripts/run-server.sh` na komputerze w LAN testowym (decyzja właściciela o bind) | jak w `test_server_sim.py`; latencja STOP z serwera zmierzona | pass (zamknięty decyzją właściciela) — tryb REST bez MQTT: rejestracja z weryfikacją ID, stan, uzbrojenie, start/stop sekcji, STOP, offline/online po zaniku zasilania; praca bez serwera; HIL-23 z serwerem; sterownik publikuje zdarzenia do brokera HA (`events_published`, `event_gaps` 0); `meta`, `event`, `cmd_result` w serwerze przez MQTT nie sprawdzone | 2026-12-13 |
| HIL-23 | Obciążenie: serwer odpytuje REST co 1 s + strumień zdarzeń; latencja STOP, `heap_min_free`, `publish_failures`, `event_gaps` | obraz 0.3.0-dev, `diagnostics` | STOP ≤ 250 ms, brak wycieków pamięci, luki zdarzeń uzupełniane przez REST | pass — obraz 0.4.0-rc.1, serwer odpytuje REST co 1 s (`GC_REST_POLL_S=1`) przez około 36 min, strona sterownika otwarta, cykle uzbrój/sekcja/STOP z serwera i panelu, wyjęcie kabla LAN w trybie `both`: STOP 1 ms, `internal_min_free` 109 200 B bez zmian, `alloc_failures`, `publish_failures`, `event_gaps`, `history.dropped` 0, brak resetów, historia w serwerze bez luk w czasie testu (rozdz. 5) | 2026-12-13 |
| HIL-24 | Dioda stanu WS2812 (firmware 0.3.0): kolejność kolorów, jasność, stany | commissioning: `led 40 0 0`, `led 0 40 0`, `led 0 0 40`, `led off` — zapisać **widziany** kolor; obraz sterownika: `POST /api/v1/signals/test`, stany rozbrojony / automat / podlewanie (zestyki bez zaworów) / STOP / niepotwierdzony alarm / cisza nocna, porównać z `GET status` → `signals` | kolory i miganie zgodne z `docs/API.md` (Sygnalizacja); przy zamienionych R/G zbudować z `CONFIG_GC_LED_ORDER_GRB=n` i powtórzyć; jasność 15 % czytelna w dzień | pass — kolejność RGB po poprawce (`14eadf8`); standby żółta, podlewanie niebieska, STOP czerwona ~2 s, automat zielona, test sygnalizacji; FAULT czerwona szybko migająca (obraz testowy); jasność czytelna w każdych warunkach (obserwacja właściciela) | 2026-12-13 |
| HIL-25 | Brzęczyk (firmware 0.3.0): słyszalność, częstotliwość, sygnały | commissioning: `beep 200`, `beep 200 1000`, `beep 200 4000` (pasywny czy aktywny, najlepsza częstotliwość → `CONFIG_GC_BUZZER_FREQ_HZ`); obraz sterownika: STOP z panelu, nowy alarm krytyczny, potwierdzenie, cisza nocna; latencja STOP mierzona w trakcie sygnału | STOP: jeden dźwięk 400 ms; alarm: 3 krótkie, powtórka po 10 min, potwierdzenie wycisza; w ciszy nocnej tylko potwierdzenie STOP; STOP ≤ 250 ms także podczas sygnału | pass — 4000 Hz (nowy domyślny); STOP: jeden dźwięk także w ciszy nocnej; alarm krytyczny (obraz testowy): 3 krótkie, powtórka po 10 min, potwierdzenie wycisza; STOP w trakcie sygnału: `last_stop_latency_ms` 0 (poniżej 1 ms) | 2026-12-13 |
| HIL-26 | Aktualizacja firmware przez panel i z serwera (firmware 0.4.0, ADR-032/034) | obraz sterownika z wydania przez zakładkę System, bez zaworów: 1) poprawny obraz z SHA-256 → restart, `pending_verify`, po 60 s `ota_confirmed`; 2) obraz commissioning, stary obraz bez znacznika, zła suma → odrzucone, blokada zwolniona; 3) wyjęcie kabla LAN w trakcie wysyłania → `ota_incomplete`, stara wersja działa; 4) zanik zasilania w trakcie zapisu → start starej wersji; 5) obraz testowy, który się nie zatwierdza (np. bez Ethernetu) → rollback po 180 s; 6) przy uzbrojonym sterowniku → `409 must_disarm`; obserwować przekaźniki przy restarcie; 4) z GardenControl Server: token bez uprawnienia `firmware` → odrzucone, token z uprawnieniem → obraz z wydania (Ustawienia → Firmware) przyjęty, restart, `ota_confirmed`, w serwerze nowa wersja | każdy przypadek jak w `docs/API.md` („Aktualizacja firmware”); przekaźniki nie klikają; po rollbacku działa poprzednia wersja z konfiguracją | pass (zamknięty decyzją właściciela) — panel: odmowa przy uzbrojonym, obrazie commissioning i złej sumie; poprawny obraz → restart, `ota_1`, `pending_verify`, `ota_confirmed` po 60 s, przekaźniki nie klikały; wysyłka z GardenControl Server działa (właściciel, `v0.4.0-rc.1`); nie wykonano: przerwanie sieci i zasilania w trakcie, rollback | 2026-12-13 |
| HIL-27 | Wi-Fi i PSRAM (firmware 0.4.0, ADR-033) | antena na U.FL; commissioning `info` (PSRAM) i `wifi_scan`; sterownik w trybie `wifi`, potem `both`: przyłączenie, adres, RSSI w diagnostyce, panel i MQTT przez Wi-Fi, wyłączenie AP → ponowne łączenie, w trybie `both` wyjęcie kabla LAN; zasilanie tylko z USB przy nadawaniu (brownout?); `memory.internal_min_free` i `psram` po teście obciążenia HIL-12 | PSRAM około 8 MB; połączenie WPA2/WPA3, RSSI > −70 dBm przy antenie; łączy się ponownie samo; STOP i panel działają; brak resetów brownout | pass — PSRAM 8 MB; tryb `both`: Wi-Fi WPA2, RSSI −52…−57 dBm; wyjęcie LAN bez utraty MQTT; ponowne łączenie po wyłączeniu AP; tryb `wifi`; brak brownout przy USB; po obciążeniu `reconnects` 0, `internal_min_free` 109 KB, PSRAM wolne 8,33 MB; commissioning `wifi_scan` nie użyty | 2026-12-13 |
| HIL-28 | Po zaniku zasilania: ponowne uzbrojenie i wznowienie (firmware 0.5.0, ADR-040) | obraz sterownika, bez zaworów, sekcja na K1; w panelu „Po zaniku zasilania”: obie opcje, limit 5 min. 1) `auto`, sekcja K1 na 5 min, po około 1 min odcięcie zasilania na 10 s; 2) to samo z przerwą 6 min; 3) przycisk RESET w trakcie sekcji (w 0.5.0 pominięte decyzją właściciela 2026-12-17: płytka w obudowie, firmware widzi RESET jako `poweron`, tak jak w próbie 1); 4) usunięta decyzją właściciela 2026-12-17 — panel nie ma przycisku restartu, a aktualizacja wymaga rozbrojenia; brak uzbrojenia po `sw` sprawdza `tests/test_power_loss.cpp`; 5) STOP, potem odcięcie zasilania; 6) wejście STOP zwarte przy podaniu zasilania; 7) kabel LAN wyjęty przed podaniem zasilania (bez SNTP), włożony po 6 min; 8) spadek napięcia z zasilacza regulowanego (`brownout`, jak HIL-06) w trakcie sekcji; 9) opcje wyłączone — odcięcie zasilania w trakcie sekcji | 1, 3, 8: `auto` po starcie, K1 ponownie ON dopiero po ustaleniu czasu, na pozostały czas (+≤ 30 s), historia `interrupted`, `power_rearmed`, `power_resumed`; 2: `auto`, K1 OFF, `power_resume_skipped expired`; 5, 9: rozbrojony, K1 OFF (9: `interrupted` w historii); 6: rozbrojony, K1 OFF; 7: `auto`, K1 OFF, `power_resume_skipped time_unknown`; przekaźniki nie klikają przy starcie | pass (z ograniczeniem przyjętym przez właściciela) — 0.5.0-rc.7: próby 1, 2, 5, 6, 7, 9 zgodne z oczekiwaniem; próba 8: `brownout`, uzbrojenie i wznowienie działają, ale przy powrocie napięcia przekaźniki pracujące przed spadkiem włączają się na chwilę przed startem firmware (SAFETY.md, ADR-050, rozdz. 5) | 2026-12-17 |
| HIL-29 | Szybki test sekcji i Cycle & Soak (firmware 0.5.0, ADR-041/042) | obraz sterownika, bez zaworów, sekcje na K1–K7, zawór główny na K8 (lead/lag 1 s). 1) tryb serwisowy → „Testuj wszystkie sekcje” 10 s; obserwować diody przekaźników i `GET status` → `service_test`; 2) w trakcie „Przerwij test”, potem znowu test i STOP; 3) program z dwiema sekcjami: `cycle_s` 60, `soak_s` 120, kroki 120 s i 60 s, z przeplataniem i bez; `GET history` po zakończeniu | 1: K8 ON, K1…K7 kolejno po 10 s, nigdy dwie sekcje naraz, kolejna włącza się w chwili wyłączenia poprzedniej (słychać dwa kliknięcia), K8 OFF 1 s po ostatniej; `service_test_finished completed`; 2: wszystko OFF, tryb serwisowy zostaje / po STOP rozbrojony; 3: cykle po 60 s, w fazie `soak` K8 OFF i żadna sekcja, z przeplataniem druga sekcja podlewa w czasie wsiąkania pierwszej; brak alarmów | pass — 0.5.0-rc.7, bez zaworów: test 7 sekcji po 10 s bez przerw (`completed`), „Przerwij test” (tryb serwisowy zostaje), STOP z DI1 (rozbrojony); program z cyklami 60 s i wsiąkaniem 120 s z przeplataniem i bez, oba `completed`; K8 i diody przekaźników zgodnie z oczekiwaniem (właściciel); bez alarmów (rozdz. 5) | 2026-12-17 |
| HIL-30 | Liczniki eksploatacyjne w NVS (firmware 0.5.0, ADR-043) | po HIL-29 System → Liczniki: zanotować załączenia K1 i K8; poczekać ponad minutę; restart programowy (`sw`) przez ponowne wgranie tego samego obrazu — panel nie ma przycisku restartu; po `ota_confirmed` (60 s) odcięcie zasilania na 10 s; zerowanie jednej sekcji i wszystkich; diagnostyka `nvs` po teście | liczniki po restarcie i zaniku zasilania takie jak przed (zmiany z ostatniej minuty mogą przepaść); daty „od”; zerowanie tylko sesją hasłem, zdarzenie `usage_reset`; brak błędów NVS | pass — 0.5.0-rc.7: liczniki bez zmian po restarcie `sw` i po odcięciu zasilania (właściciel), `usage_reset` jednej sekcji i wszystkich w historii, `nvs_ok` true (rozdz. 5) | 2026-12-17 |
| HIL-31 | MQTT w czasie podlewania (firmware 0.5.0, ADR-044) | obraz sterownika, bez zaworów, serwer połączony przez MQTT (broker, którego używa serwer); program z co najmniej trzema krokami po 100 s; po zakończeniu `GET /api/v1/diagnostics` → `mqtt`; historia zdarzeń w serwerze | `mqtt.outbox_deleted: 0` i `publish_lost: 0`; zdarzenia `zone_*`/`program_*` w serwerze najwyżej kilka sekund po czasie sterownika (przed poprawką 25–30 s); po `program_finished` serwer od razu przestaje pokazywać „pracuje” | pass — 0.5.0-rc.3: program z harmonogramu, 8 kroków / 32 cykle Cycle & Soak z przeplataniem, 82 min; 67 zdarzeń, wszystkie przez MQTT (żadne przez REST), opóźnienie w serwerze 0–1 s (rc.1 tego ranka: 25–30 s); `outbox_deleted`, `publish_lost`, `outbox_full`, `publish_failures` = 0, `connects` 1; „pracuje” zniknęło po zakończeniu (rozdz. 5) | 2026-12-15 |
| HIL-32 | Przycisk uzbrojenia i kolory trybów (firmware 0.5.0, ADR-045) | obraz sterownika, bez zaworów; przycisk NO (albo zwora) DI2–DGND z funkcją „przycisk uzbrojenia”, DI1 = STOP. 1) krótkie wciśnięcie; 2) przytrzymanie ponad 1 s; 3) ponowne przytrzymanie w automacie; 4) STOP, potem przytrzymanie przycisku przy wciśniętym STOP; 5) przycisk zwarty przed podaniem zasilania i trzymany 10 s; 6) przytrzymanie w ciszy nocnej; 7) tryby z panelu: rozbrojony, ręczny, serwis, automat, podlewanie (K1) — zapisać **widziany** kolor, także przy jasności nocnej; porównać z `GET status` → `signals`, `GET history` | 1, 5: bez zmian; 2: `auto`, dioda zielona szybko miga 2 s, dźwięk krótki i długi; 3: to samo potwierdzenie, `info arm_button`; 4: odmowa — czerwona szybko miga 2 s, dwa długie dźwięki, `command_rejected stop_input_active`; 6: dźwięk słychać; 7: żółta, fioletowa, turkusowa, zielona, niebieska — każdą da się odróżnić z kilku metrów | pass — 0.5.0-rc.4/rc.5, przycisk na DI8, STOP na DI1: wszystkie kroki zgodne z historią zdarzeń i obserwacją właściciela; kolory (także niebieska w trakcie podlewania) do odróżnienia przy jasności nocnej 25 %, sygnały uzbrojenia i odmowy słyszalne w ciszy nocnej; krok 5: rozbrojony sterownik po włączeniu zasilania z wciśniętym przyciskiem nie uzbraja się (rozdz. 5) | 2026-12-17 |
| HIL-33 | Aktualizacja firmware przy połączonym MQTT (firmware 0.5.0, ADR-046) | obraz sterownika z poprawką (od 0.5.0-rc.5) już na płytce, MQTT włączone i połączone (`GET diagnostics` → `mqtt.connected: true`), sterownik rozbrojony, bez zaworów. Wysłać obraz z wydania (może być ta sama wersja): 1) z panelu; 2) z GardenControl Server; `GET history` po każdej próbie | oba razy `ota_started` → `ota_applied` po kilkunastu sekundach, restart `sw`, `ota_confirmed` po 60 s; żadnego `reset_abnormal task_wdt`; MQTT łączy się ponownie | pass — wysyłka przy połączonym MQTT z serwera (0.5.0-rc.5 → rc.5: `ota_started` → `ota_applied` 10 s) i z panelu (rc.5 → rc.6: 11 s); oba razy restart `sw`, `ota_confirmed` po około 60 s, bez `task_wdt`, MQTT łączy się ponownie (rozdz. 5) | 2026-12-17 |
| HIL-34 | RS485: magistrala, wykrywanie i odczyt modułu (firmware 0.6.0, ADR-052) | moduł Waveshare Modbus RTU Analog Input 8CH (SKU 25821) podłączony według `HARDWARE.md`, „RS485 — podłączenie”; sterownik rozbrojony, bez zaworów. 1) panel → RS485 → włączyć, 9600 8N1, zapisać, „Szukaj (adresy 1–32)”; 2) dodać znaleziony moduł, zapisać, porównać zakresy i odczyty; 3) `GET rs485`: pole `echo`, `stats` po co najmniej 10 min; 4) odłączyć przewód A na 30 s i podłączyć; 5) wyłączyć i włączyć zasilanie modułu; 6) w trakcie wyszukiwania 1–247 uruchomić sekcję i nacisnąć STOP; 7) wyszukiwanie przy odłączonym module; 8) moduł na liście pod adresem 1: „Nadaj wolny adres”, potem wyłączyć i włączyć jego zasilanie; 9) podłączyć drugi nowy moduł, wyszukać i „Dodaj” | 1) moduł znaleziony pod swoim adresem jako „8 wejść analogowych”; 2) odczyty co ok. 1 s, jednostki zgodne z zakresem; 3) `crc_errors` i `bad_replies` = 0 lub pojedyncze; 4–5) po ok. 3 s „brak odpowiedzi” z wiekiem ostatniego odczytu, po podłączeniu odczyty wracają same w ciągu ok. 5 s; 6) `last_stop_latency_ms` jak bez wyszukiwania; 8) adres 2 w panelu i po zaniku zasilania modułu, czujnik działa dalej; 9) drugi moduł dostaje adres 3, oba odpowiadają (bez drugiego modułu: zapisać „nie sprawdzono”); 7) nic nie znaleziono, sterownik działa dalej; bez restartu i bez `task_wdt` | pass (zamknięty decyzją właściciela, ADR-062): punkt 7 (0.6.0-rc.1, bez modułu), 1 i 2 (0.6.0-rc.3), 3 (0.6.0-rc.5: 50 395 z 50 395 zapytań po 14 h; 0.6.0-rc.11: 89 877 z 89 877 po 25 h), `echo` false; punkt 8: adres 1 → 2 zmieniony (0.6.0-rc.4). **Nie sprawdzono na płytce:** przerwa w przewodzie A (4), zanik zasilania modułu (5, także po zmianie adresu, 8), STOP w trakcie wyszukiwania (6; w symulatorze zgodnie z oczekiwaniem), drugi moduł (9) | 2026-12-26 |
| HIL-35 | Deszcz przerywa program z harmonogramu (firmware 0.6.0, ADR-053) | bez zaworów; wejście z funkcją `rain`, deszcz = zwarcie DIn–DGND; `rain.delay_s` 60, program z harmonogramu z co najmniej dwiema sekcjami po kilka minut. 1) w trakcie pierwszej sekcji zewrzeć wejście na ok. 20 s i puścić; 2) zewrzeć na ponad 60 s; 3) zwolnić wejście i odczekać 2 min; 4) ten sam program uruchomić ręcznie z panelu i zewrzeć wejście na ponad 60 s; 5) `GET history` | 1) podlewanie trwa, pulpit pokazuje odliczanie; 2) przekaźnik sekcji wyłącza się po ok. 60 s (zawór główny, jeśli jest, po swoim opóźnieniu), druga sekcja nie rusza, tryb automatyczny zostaje, bez alarmu i dźwięku awarii; 3) nic się nie wznawia; 4) program ręczny podlewa dalej; 5) `zone_stopped` i `program_finished` z kodem `rain` | pass — 0.6.0-rc.7: krótki deszcz (23 s) nie przerywa, deszcz przez 60 s kończy program z kodem `rain`, program ręczny podlewa dalej; punkt 3 zamknięty decyzją właściciela po 12 s obserwacji zamiast 2 min, brak wznowienia sprawdza też `tests/test_rain_interrupt.cpp` (rozdz. 5) | 2026-12-21 |
| HIL-36 | Czujnik ciśnienia 4–20 mA (firmware 0.6.0, ADR-054) | moduł jak w HIL-34, czujnik 0–16 bar podłączony do AI1 według `HARDWARE.md`, „Czujnik ciśnienia 4–20 mA”; manometr do porównania. 1) bez ciśnienia: dodać czujnik, zapisać, „Ustaw zero”, zapisać; 2) co najmniej trzy ciśnienia w używanym zakresie (np. ok. 1, 2 i 3 bar), za każdym razem porównać z manometrem; 3) zostawić pod ciśnieniem na 10 min; 4) odłączyć przewód od AI1+ i podłączyć z powrotem; 5) wyłączyć i włączyć zasilanie modułu; 6) zrestartować sterownik | 1) 0,00 bar, prąd ok. 4 mA; 2) różnica nie większa niż suma dokładności czujnika i manometru (zapisać obie wartości); 3) odczyt stabilny albo spada zgodnie z manometrem; 4) „brak sygnału” bez wartości ciśnienia, po podłączeniu odczyt wraca; 5) „moduł nie odpowiada”, potem odczyt wraca sam; 6) czujnik i korekta zachowane, bez alarmu i wpływu na podlewanie | pass w zakresie przyjętym przez właściciela (2026-12-21): jedno porównanie z manometrem, 1,61 bar przy 1,6 (0.6.0-rc.3); bez ciśnienia 3,98 mA; punkt 5 przez zmianę prędkości magistrali, odczyt wraca sam (0.6.0-rc.7); punkt 6 pass (0.6.0-rc.5). Nie wykonano: drugi i trzeci pomiar z manometrem, porównanie spadku przez 10 min (3), przerwany przewód (4), zanik zasilania modułu (rozdz. 5) | 2026-12-21 |
| HIL-37 | Dowolny czujnik 4–20 mA, alarmy i Home Assistant (firmware 0.6.0, ADR-057) | płytka z modułem i czujnikiem ciśnienia jak w HIL-36, konfiguracja z 0.6.0-rc.4; MQTT i Home Assistant, jeśli są używane. 1) wgrać nowy firmware i **niczego nie konfigurować**; 2) dodać na wolnym wejściu „Wilgotność gleby” bez podłączania czegokolwiek; 3) przy wyłączonym zasilaniu modułu przełożyć przewód czujnika ciśnienia na to wejście, włączyć, w formularzu wybrać „Własna skala”, `bar`, 0 i 16, **tę samą korektę co w czujniku ciśnienia**, porównać podgląd przed zapisem, zapisać; 4) ustawić alarm powyżej bieżącego ciśnienia, przekroczyć próg pompką i wrócić poniżej; 5) przy aktywnym alarmie odłączyć przewód, potem zasilanie modułu, podłączyć z powrotem; 6) w trakcie alarmu uruchomić sekcję i nacisnąć STOP; 7) zrestartować sterownik; 8) usunąć czujnik własny, przełożyć przewód z powrotem na AI1; 9) `GET diagnostics` po co najmniej 10 min z największą używaną liczbą czujników; 10) jeśli jest przetwornik innej wielkości: porównać odczyt z wzorcem w dwóch punktach | 1) czujnik ciśnienia działa od razu: ten sam numer, wejście, skala, korekta i odczyt, historia w serwerze ciągła; 2) „brak sygnału”, bez wartości i bez alarmu; 3) wartość w barach = prąd w mA − 4 + korekta (różnica do 0,01 bar; przy skali 0–16 bar 1 mA to 1 bar), AI1 „brak sygnału”; 4) jeden alarm po przekroczeniu, koniec po powrocie o histerezę; 5) przyczyna zamiast wartości, encja w HA niedostępna, alarm nie znika i nie powtarza się; 6) sekcja działa, `last_stop_latency_ms` jak zwykle; 7) wszystko zachowane; 8) encja znika z HA, ciśnienie wraca; 9) `memory.rs485_stack_min_free` ≥ 1024, `alloc_failures` 0, brak `task_wdt`; 10) zgodnie z dokładnością przetwornika (bez niego: zapisać „nie sprawdzono”) | pass (zamknięty decyzją właściciela, ADR-062): punkty 1–4, 6, 7 i 9 (0.6.0-rc.5); punkt 5: tylko utrata łączności z modułem (zmiana prędkości magistrali), alarm został; encje w Home Assistant pass (0.6.0-rc.7, 2026-12-21): wartość jak w panelu, „niedostępny” bez sygnału i bez odpowiedzi modułu, po usunięciu czujnika encja znika; punkt 3 na wejściu AI1 (czasowa zmiana typu obecnego czujnika), bez przekładania przewodów (decyzja właściciela 2026-12-19). **Nie sprawdzono na płytce:** przerwany przewód i zanik zasilania modułu przy aktywnym alarmie (5), przetwornik innej wielkości (10) | 2026-12-26 |
| HIL-38 | Próbny start nowej wersji i powrót do poprzedniej (firmware 0.6.0, ADR-059) | obraz od 0.6.0-rc.6, bez zaworów, sekcja na K1, na płytce wcześniejsza wersja (np. 0.6.0-rc.5); konfiguracja zapisana do pliku. 1) wgrać nowy obraz z panelu i **około 40 s po restarcie odciąć zasilanie** na 10 s; po włączeniu sprawdzić wersję i `GET diagnostics` → `ota`; 2) wgrać ten sam obraz jeszcze raz, w pierwszej minucie po restarcie uzbroić ręcznie i uruchomić sekcję K1 na 5 min; `GET history` | 1) po włączeniu działa poprzednia wersja z całą konfiguracją, `last_rejected_version` = nowa wersja; 2) `ota_confirmed` po około 60 s w trakcie podlewania, sekcja podlewa do końca, bez restartu i bez `ota_rollback` | pass — 0.6.0-rc.7: odcięcie zasilania po około 45–50 s próbnego startu przywraca poprzednią partycję z całą konfiguracją (druga próba; w pierwszej zasilanie zniknęło po około 20 s); sekcja uruchomiona w czasie próby podlewa pełne 300 s, `ota_confirmed` po 60 s, bez restartu (rozdz. 5) | 2026-12-21 |
| HIL-39 | Wyświetlacz OLED (firmware 0.6.0, ADR-061) | obraz od 0.6.0-rc.9, bez zaworów, sekcja na K1; moduł podłączony przy wyłączonym zasilaniu według `HARDWARE.md`. 1) commissioning: `oled sh1106`, w razie złego obrazu `oled ssd1306`; 2) sterownik: włączyć w panelu, obraz testowy, porównać z podglądem na żywo, obrót, jasność dzienna i nocna; 3) podlewanie, wsiąkanie, alarm i rozbrojenie na ekranie; 4) wygaszenie i budzenie: alarm, start podlewania, krótkie wciśnięcie przycisku uzbrojenia; 5) w trakcie podlewania odłączyć i podłączyć przewód SDA; 6) w trakcie podlewania zewrzeć SDA z SCL, potem każdy z nich z GND (nigdy z VCC), wykonać STOP; 7) doba pracy, diagnostyka | 1–2) ramka przy czterech krawędziach, obraz jak w podglądzie; 4) krótkie wciśnięcie budzi i nie uzbraja; 5–6) podlewanie i STOP bez zakłóceń, brak alarmu I2C przekaźników i restartu, `display.errors` rośnie, obraz wraca w ciągu ok. 30 s od naprawy; 7) `internal_free` bez trendu spadkowego, `display_stack_min_free` z zapasem | pass (zamknięty decyzją właściciela) — 0.6.0-rc.11, rozdz. 5; obraz, budzenie przyciskiem, odłączenie SDA w trakcie podlewania i doba pracy (25 h 27 min) zgodne; nie wykonano: zwarcia SDA/SCL w trakcie podlewania (punkt 6); nie odnotowano: `display.errors`, obrót, jasność nocna, ekran wsiąkania | 2026-12-23 |
| HIL-40 | Przepływomierz impulsowy (firmware 0.7.0, ADR-063) | obraz od 0.7.0-rc.1, bez zaworów, sekcja na K1; YF-B10 podłączony przy wyłączonym zasilaniu według `HARDWARE.md`, układ A. 1) napięcie między DI a DGND bez czujnika (multimetr); 2) commissioning: `di 20` i `pulses <DI> 20`, obracać turbinkę powoli, potem dmuchać; 3) sterownik: włączyć w panelu, dmuchać, porównać pulpit z diodą wejścia; 4) w trakcie dmuchania ręczne podlewanie K1 i STOP; 5) odłączyć żółty przewód; 6) restart po co najmniej minucie od ostatnich impulsów; 7) przywrócić wejściu zwykłą funkcję i sprawdzić je zwarciem do DGND. Test jest na sucho; dokładność i kalibracja z wodą (≥ 20 l, powtórzony pomiar w ±5 %) po montażu w rurze, osobno | 2) dioda miga, liczba impulsów rośnie, bez ruchu stoi w miejscu; 3) l/min rośnie i spada w ok. 2 s, historia bez wpisów z tego wejścia; 4) podlewanie i STOP bez zmian; 5) „brak impulsów”, bez alarmu; 6) suma zachowana; 7) wejście działa jak przed próbą | w toku — punkty 3, 4 i 6 w porządku (właściciel, obraz 0.7.0-rc.1, rozdz. 5); niezgłoszone: 1, 2, 5 i 7 | — |

Wyniki należy wpisywać wyłącznie po faktycznym pomiarze, z opisem metody i dowodem (log/zdjęcie).

## 5. Wyniki z płytki

### Sesja stołowa 1 — 2026-12-12

Warunki: zasilanie wyłącznie z USB-C komputera właściciela (Windows 11), bez obciążeń na przekaźnikach, kabel LAN
podłączony. Narzędzia: esptool 4.14.0, esp-idf-monitor 1.11.0 (te same wersje co w ESP-IDF v5.5.6 projektu).
Polecenia według [FIRST_FLASH.md](FIRST_FLASH.md). Dowód: logi konsoli wklejone przez właściciela do sesji Claude Code.
Adres MAC i adres IP nie są zapisywane w repozytorium.

**HIL-01, identyfikacja (`chip_id`, `flash_id`, `get_security_info`):**
- Układ: `ESP32-S3 (QFN56) (revision v0.2)`, `Features: WiFi, BLE, Embedded PSRAM 8MB (AP_3v3)`, kwarc 40 MHz.
- USB: `USB mode: USB-Serial/JTAG`, port COM z `VID_303A`. Mostka USB-UART brak, zgodnie z ADR-016.
- Flash: `Manufacturer: 46`, `Device: 4018`, `Detected flash size: 16MB`, `Flash type set in eFuse: quad`,
  `Flash voltage set by eFuse to 3.3V`. Bootloader GardenControl: `SPI Flash Size : 16MB`, `spi_flash: detected chip: generic`.
- Zabezpieczenia: `Secure Boot: Disabled`, `Flash Encryption: Disabled`, `SPI_BOOT_CRYPT_CNT: 0x0`,
  `BLOCK_KEY0…5 - USER/EMPTY`. eFuse nie zmieniano.
- Oznaczenie PCB (odczyt właściciela): **„ESP32-S3-POE-ETH-8DI-8RO”**. Zamówiony był wariant bez PoE. Wiki
  producenta opisuje jedną płytkę w dwóch wersjach („includes both common network port and POE Ethernet port
  versions”; port PoE „can be connected to PoE module (PoE port version only)”), ale nie podaje, jak je odróżnić. Do
  sprawdzenia: czy moduł PoE jest wlutowany i jaki SKU jest na opakowaniu. Jeśli moduł jest, a switch podaje PoE,
  płytka ma dwa źródła zasilania naraz.
- Moduł PoE **nie jest wlutowany** (oględziny właściciela). Płytka to więc wariant bez PoE na wspólnej PCB, zgodny
  z zamówieniem. Jedno źródło zasilania (USB-C).
- Nie odczytano jeszcze: napisu na module ESP32-S3 i rewizji PCB.
- Wniosek: układ z 8 MB PSRAM w obudowie i 16 MB flash jest zgodny z N16R8. Firmware nie używa PSRAM (ADR-016).

**HIL-02, kopia fabrycznej flash:**
- Dwa odczyty `read_flash 0 0x1000000`, każdy 16 777 216 B w 384 s.
- Oba pliki: SHA-256 `e237d55046a1919f7879ea7a493fdadbb270265996cc63b1a8ebef5a65b5c988`.
- Kopia jest u właściciela, poza repozytorium.
- Do potwierdzenia: że kopia powstała przed wgraniem GardenControl (zawiera program producenta) i że NVS
  wyczyszczono (`erase_region 0x9000 0x20000`) przed wgraniem commissioning.

**Commissioning 0.2.0** (`gardencontrol-commissioning-0.2.0.bin`, SHA-256 `f6980559…`):
- Wgranie: 4× `Hash of data verified`, start z `ota_0`.
- Log startu: `App version: 0.2.0`, `ELF file SHA256: 0f5c188fb...` (zgodny z `dist/0.2.0`),
  `gc.board: reset=usb relays=1 inputs=1 rtc=1/0 nvs=1`.
- `info`: `chip: esp32s3 rev 0.2 cores=2 flash=16777216 bytes`, `reset: usb abnormal=0`, `heap free=348880`.
- `i2c_scan`: `0x20` (TCA9554), `0x51` (PCF85063) i dodatkowo **`0x53`**. Urządzenie pod 0x53 nie jest opisane
  w źródłach S1–S5. Firmware go nie adresuje. Do zidentyfikowania (oględziny układów przy RTC, schemat od producenta).
- `relays`: `input=0x00 output=0x00 polarity=0x00 config=0x00`, K1–K8 `latch=0 pin=0`. To stan logiczny ekspandera,
  nie pomiar styków (HIL-03 nadal wymaga miernika albo obserwacji).
- `di`: `energised=00000000`, `raw_levels=0xff`, nic nie podłączone. Zgodne z pull-up i logiką odwróconą.
- `rtc`: `rtc time INVALID (oscillator stop flag or implausible)`. Zgodne z oczekiwaniem: czasu nie ustawiał
  GardenControl (brak znacznika), a flaga OS mogła zostać po montażu. Bateria podtrzymująca: do sprawdzenia.
- `eth`: `link up` około 2 s po starcie interfejsu, adres z DHCP w LAN, `rst_gpio=39`. Działanie z resetem na GPIO39
  nie dowodzi jeszcze, że GPIO39 jest połączony z RST W5500.

### Uwagi do kolejności (audyt v0.2.0)
- Po HIL-02 (kopia fabrycznej flash) i przed pierwszym wgraniem GardenControl wyczyścić jednorazowo partycję NVS: `python -m esptool --chip esp32s3 -p PORT erase_region 0x9000 0x20000` (adres i rozmiar z `partitions.csv` — sprawdzić przed wykonaniem). Pozostałości fabrycznego firmware w NVS nie mogą być interpretowane jako konfiguracja. Partycja `history` (0x630000) nie wymaga czyszczenia: sektory bez nagłówka `GCH1` są traktowane jako puste (ADR-020).
- HIL-12/HIL-16: zmierzyć latencję STOP także przy burzy pakietów broadcast w LAN (zadanie silnika ma priorytet 16, odbiór W5500 15 — ADR-023) i odnotować `diagnostics.memory.heap_min_free` oraz `alloc_failures` po teście `PUT config` z maksymalną konfiguracją.
- Okno między resetem MCU a `board_early_init` (HW-1) jest ryzykiem sprzętowym: jeśli HIL-04/05 pokażą przekaźnik ON w bootloaderze, rozważyć hook bootloadera zerujący TCA9554 i obowiązkowo niezależne odcięcie zasilania zaworów.

### Sesja stołowa 1, ciąg dalszy — 2026-12-13

**HIL-08, `relay_pulse <n> 1000 CONFIRM` dla K1–K8:**
- Każdy kanał: `readback during pulse: ok mask=` równy dokładnie bitowi kanału (K1 `0x01` … K8 `0x80`),
  po impulsie `mask=0x00 OK`. Bity P0–P7 odpowiadają K1–K8, aktywny stan wysoki.
- Wyjątek w logu: dla K2 brak linii `readback after` i `Note`. Kod drukuje te trzy linie razem, po wyłączeniu kanału.
  Następne polecenie (K3) przeszło kontrolę wstępną „wszystkie wyjścia OFF”. Wniosek: K2 był wyłączony, a w logu
  zabrakło wydruku albo fragmentu wklejenia. Do powtórzenia.
- Powtórzenie z obserwacją płytki: właściciel potwierdził, że dla każdego kanału przełącza się właściwy przekaźnik
  („wszystko jest ok”). Metoda pomiaru styków (miernik czy obserwacja) nie została opisana.

**HIL-10, odłączenie kabla LAN:**
- `W gc.eth: link down` po wyjęciu kabla, `eth` → `link=0`, po włożeniu `I gc.eth: link up` i po około 2 s
  ponownie adres z DHCP.
- Uwaga: przy `link=0` polecenie `eth` nadal pokazuje ostatni adres IP. W commissioning to tylko informacja.
  Sterownik ma zgłaszać brak łączności według stanu linku (do sprawdzenia w HIL-17).

**HIL-11, RTC:**
- `rtc set 1797116544` → `ESP_OK`, `2026-12-12T23:02:24Z`. Po 8 s `rtc` → `utc=1797116552`, czas biegnie.
- **W gnieździe nie ma baterii** i właściciel nie ma jej teraz pod ręką. Podtrzymania czasu i dryftu po zaniku
  zasilania nie da się sprawdzić. Bez baterii czas po każdym zaniku zasilania musi zostać odrzucony (flaga OS),
  a sterownik bierze czas z SNTP.
- Typ baterii: wiki podaje tylko „RTC battery header”. Na stronie produktu, w części, której nie udało się odczytać
  dosłownie, jest zapis „1220 … supports only rechargeable 3V~3.3V Batt”. Przed zakupem potwierdzić u producenta.
  Do czasu potwierdzenia nie wkładać zwykłej, nieładowalnej CR1220.

**HIL-11, zanik zasilania bez baterii:** po odłączeniu USB na około 10 s i ponownym podłączeniu `rtc` →
`rtc time INVALID (oscillator stop flag or implausible)`, `info` → `rtc present=1 valid=0`. Czas bez baterii
jest poprawnie odrzucany.

**HIL-05, `reset_test 1 <tryb> CONFIRM`** (K1 załączony, reset po 1 s):
- `restart_raw`: `rst:0xc (RTC_SW_CPU_RST)`, `gc.board: reset=sw` po 189 ms od startu bootloadera.
- `panic`: `abort()`, zapis core dump do flash około 40 ms (`11743` → `11784`), `reset=panic` po 207 ms od startu.
- `wdt`: TWDT po około 5 s, zapis core dump około 80 ms (`12808` → `12888`), `reset=task_wdt` po 206 ms od startu.
- Po resecie programowym USB się nie odłącza, monitor pokazał cały log bez ponownego łączenia.
- Wniosek z logów (nie pomiar): K1 może pozostać załączony od resetu do `board_early_init`, czyli w przybliżeniu
  zapis core dump plus około 0,2 s startu. Czy styki faktycznie tak się zachowują, wymaga obserwacji K1
  albo miernika. Po restarcie nie wpisano `relays`.
- HIL-04 (tryb pobierania) odłożony przez właściciela.

**HIL-03 i HIL-05, obserwacja właściciela:**
- Przy podłączeniu USB (commissioning) żaden przekaźnik nie klika.
- Przy `reset_test 1 restart_raw|panic|wdt` K1 był załączony „około sekundę” i wyłączył się po resecie, po czym
  `relays` → `output=0x00`, K1–K8 `latch=0`.
- Niezgodność do wyjaśnienia: w trybie `wdt` log pokazuje około 6 s od załączenia do resetu (`t=6737` → `12881` ms).
  Oszacowanie „około sekundę” jest więc niedokładne albo dotyczyło innego testu. Do powtórzenia ze stoperem
  albo miernikiem.

**HIL-17, obraz sterownika 0.2.0** (`gardencontrol-controller-0.2.0.bin`, `ELF file SHA256: 25320886a...`, zgodny z `dist/0.2.0`):
- Start: `reset=usb relays=1 inputs=1 rtc=1/0 nvs=1`, `config load: empty rev=0`, `history: … torn records 0`,
  `wall time invalid until SNTP sync - scheduler inactive`, `http server on port 80`, link i DHCP po około 3 s.
- Po około 30 s `rtc updated from sntp: ESP_OK`.
- Kod setup wypisany na konsoli USB (`W gc.net: *** SETUP CODE …`). Kod wylosowany przy pierwszym starcie
  przepadł po RESET, bo monitor połączył się ponownie dopiero po jego wypisaniu. Kod z kolejnego startu zadziałał.
- Właściciel ustawił hasło i zalogował się. Panel pokazuje: rozbrojony, sprzęt niezweryfikowany, przekaźniki wyłączone.
- Ciąg dalszy (obserwacja właściciela): konfiguracja z sekcją testową na K1 zachowana po restarcie, po starcie
  sterownik rozbrojony. Po uzbrojeniu ręczny start sekcji na 1 minutę: K1 załączył się i sam wyłączył po minucie.
  Ponowny start i STOP w panelu: K1 wyłączony, sterownik rozbrojony, zgodnie z SAFETY.md („STOP … domyślnie
  rozbraja”). Latencji STOP nie mierzono (HIL-12).
- `GET diagnostics` (zakładka System, uptime 405 s): `reset_reason: poweron` (ESP32-S3 zgłasza tak też reset
  przyciskiem RESET/EN), `rtc_valid_at_boot: true`, `sntp_synced: true`, `relays_ok: true`, `tca9554_errors: 0`,
  `tca9554_reinit: 0`, `heap_min_free: 256040`, `largest_block: 229376`, `alloc_failures: 0`, `history.dropped: 0`,
  `write_errors: 0`, `torn_records: 0`, `command_queue_dropped: 0`, `link_changes: 1`, Modbus wyłączony
  z zablokowanymi wyjściami, MQTT wyłączone.
- `last_stop_latency_ms: 0`: STOP był przed tym restartem, a wartość nie przetrwa restartu. Do powtórzenia.
- Diagnostyka wymaga tokenu w nagłówku (`Authorization: Bearer`). Adres wpisany ręcznie w nowej karcie
  zwraca `{"error":"unauthorized"}`, zgodnie z API.md. Odczyt przez panel: zakładka System.
- STOP z panelu w trakcie sekcji (bez obciążenia sieci): odpowiedź API `latency_ms` = **3 ms** (od przyjęcia żądania
  HTTP do potwierdzenia wyłączenia wyjść), `last_stop_latency_ms` = **0** (od zgłoszenia STOP do `all_off` w silniku,
  rozdzielczość 1 ms, czyli poniżej 1 ms). Oba czasy to pomiar programowy bez czasu zwolnienia styków przekaźnika.
  Latencja pod obciążeniem HTTP/MQTT to osobny test (HIL-12).
- Uwaga do backlogu: `last_stop_latency_ms: 0` znaczy zarówno „STOP poniżej 1 ms”, jak i „STOP jeszcze nie było”.
  Do rozważenia `null` przed pierwszym STOP albo rozdzielczość w µs.

**HIL-20, zanik zasilania w trakcie sekcji** (sekcja K1 na 60 s, po około 10 s wyjęte USB, po kilku sekundach włożone):
- Po starcie: sterownik rozbrojony, K1 wyłączony (obserwacja właściciela i panel).
- Historia (od najnowszych): `Alarm ustąpił — Czas nieustalony`, `Czas time_valid` (po SNTP), `Alarm — Czas
  nieustalony — harmonogram wstrzymany`, `Start systemu poweron · outputs_off · 2` (rewizja konfiguracji 2), wcześniej
  `Start sekcji Test1 · manual · 60` i zmiany trybu. Zdarzenia sprzed zaniku zasilania zachowane, przed SNTP zdarzenia
  mają czas względny (`+0 s`).
- `torn_records: 0`, `rtc_valid_at_boot: false`: bez baterii czas po zaniku zasilania odrzucony, harmonogram
  wstrzymany do SNTP.
- Uwaga do backlogu: po starcie historia nie zaznacza, że sekcja przerwana zanikiem zasilania nie dobiegła końca
  (jest `Start sekcji`, brak `Stop sekcji`). Do rozważenia zdarzenie „przerwane przez restart” przy starcie.

**HIL-09 i HIL-19, wejście DI1** (obraz sterownika 0.2.0, zwarcie DI1–DGND przewodem lub pęsetą; producent:
„Supports passive (dry contact) and active (wet contact) digital input”, „Input voltage: 5V~36V”):
- Zwarcie DI1–DGND zapala diodę wejścia na płytce, a panel pokazuje DI1 jako aktywne. Polaryzacja zgodna z firmware
  (pull-up, logika odwrócona).
- DI1 z funkcją `stop`, sekcja K1 w trakcie pracy: zwarcie DI1 wyłącza K1.
- Przy zwartym DI1 uzbrojenie jest niemożliwe.
- Po rozwarciu DI1 sterownik daje się uzbroić. DI2–DI8 zwierane kolejno do DGND: aktywne właściwe wejście w panelu.
- Nie sprawdzono jeszcze: czasu debounce i wejścia aktywnego (wet contact).

**HIL-18, MQTT:**
- **Decyzja właściciela (2026-12-13):** test na produkcyjnym brokerze MQTT z Home Assistant, bo brokera testowego
  nie ma. To odstępstwo od zasady „MQTT tylko z lokalnym brokerem testowym” (CLAUDE.md). Zalecenia przekazane
  właścicielowi przed testem: osobne konto z ACL `gardencontrol/<device_id>/#` i `homeassistant/#`, `allow_arm`
  wyłączone, hasło tylko przez panel, świadomość braku TLS. Konfigurację brokera wykonuje właściciel. Agent jej
  nie zmieniał i nie zna danych logowania.
- Wynik (obserwacja właściciela): sterownik połączony, HA wykrył urządzenie (discovery), start sekcji K1 i STOP
  z HA działają.
- Odłączenie kabla LAN: po pewnym czasie encje w HA niedostępne (LWT). Po podłączeniu wracają same.
- Start K1 z HA przy rozbrojonym sterowniku: nie uruchamia się. HA nie pokazuje żadnego komunikatu (wynik trafia
  tylko do `B/cmd_result`). Uwaga do backlogu: brak informacji zwrotnej w HA o odrzuconym poleceniu.
- Odłączenie i ponowne podłączenie zasilania: MQTT łączy się samo.
- Nie sprawdzono na płytce: odrzucenia poleceń retained i z flagą DUP (wymaga klienta MQTT; pokryte testami
  hosta i E2E symulatora), restartu brokera, czasu wykrycia LWT.

**HIL-04 i HIL-05, pomiar stoperem** (commissioning 0.2.0 wgrany ponownie, K1 bez obciążenia, czas mierzony
przez właściciela stoperem i na słuch; rozdzielczość około 0,5 s):
- T1 `reset_test 1 wdt CONFIRM`: K1 załączony przez około 6 s (1 s opóźnienia, 5 s TWDT, restart), potem wyłączony.
  Wcześniejsze „około sekundę” dotyczyło innych trybów.
- T2 `reset_test 1 wdt CONFIRM` i w trakcie sam RESET (EN): K1 wyłącza się „praktycznie od razu” po RESET.
- T3 `reset_test 1 wdt CONFIRM`, potem BOOT przytrzymany + RESET (tryb pobierania ROM): **K1 pozostaje załączony
  przez cały postój (obserwowane około 20 s)**. Po samym RESET (normalny start) K1 się wyłącza.
- Wniosek: TCA9554 nie resetuje się z MCU i trzyma stan wyjść, a w trybie pobierania żaden kod GardenControl nie
  działa. Hak w bootloaderze 2. stopnia nie pomoże, bo tryb pobierania to kod ROM. Ryzyko HW-1 jest potwierdzone
  i **nie da się go usunąć programowo**.
- Konsekwencje (dopisane do SAFETY.md):
  - niezależne odcięcie zasilania zaworów jest obowiązkowe przed podłączeniem wody;
  - przed każdym wgrywaniem firmware i każdym podłączeniem USB do komputera: STOP i odcięcie zasilania zaworów.
    esptool i monitor przełączają układ w tryb pobierania sygnałami USB.
- Po testach obraz sterownika 0.2.0 wgrany ponownie. Logowanie tym samym hasłem działa, a konfiguracja (w tym MQTT)
  zachowana w NVS po przejściu przez commissioning.

**HIL-15, HIL-24, HIL-25, commissioning 0.3.0-dev** (`dist/0.3.0-dev` z `f87eab9`, sumy sprawdzone):
- `led 40 0 0` → widać **zielony**, `led 0 40 0` → **czerwony**, `led 0 0 40` → niebieski, `led off` → zgaszona.
  Czerwony i zielony są zamienione: dioda na płytce przyjmuje kolejność RGB, nie GRB z noty WS2812. Domyślne
  `CONFIG_GC_LED_ORDER_GRB` zmienione na `n`. Do powtórzenia na nowym buildzie.
- `beep`, `beep 200 1000`, `beep 200 2700`, `beep 200 4000`: wszystkie słychać, najlepiej 4000 Hz. Ton zależy od
  częstotliwości, więc to brzęczyk sterowany PWM (pasywny). Domyślne `CONFIG_GC_BUZZER_FREQ_HZ` zmienione
  z 2700 na 4000.
- Przy RESET i ponownym podłączeniu USB nie słychać brzęczyka i dioda nie błyska. Dioda ustawiona na zielony przed
  RESET gaśnie po starcie.
- Nowy build `dist/0.3.0-dev` z `14eadf8` (`CONFIG_GC_LED_ORDER_GRB=n`, 4000 Hz), commissioning:
  `led 40 0 0` → czerwony, `led 0 40 0` → zielony, `led 0 0 40` → niebieski; `beep` (domyślnie 4000 Hz) słychać.
  Kolejność kolorów poprawna.
- Sterownik 0.3.0-dev wgrany na NVS z 0.2.0: konfiguracja (sekcja, DI1 = STOP, MQTT) i hasło zachowane. Dioda
  w stanie rozbrojonym żółta (`standby`), zgodnie z API.md. Test w ciszy nocnej (domyślnie 22:00–07:00).

**HIL-24, HIL-25, HIL-21, sterownik 0.3.0-dev** (`build: elf:4c96dcec6`, zgodny z `dist/0.3.0-dev` z `14eadf8`;
cisza nocna aktywna, `brightness_pct: 3`):
- Dioda: ręczny start K1 → niebieska; STOP → czerwona przez około 2 s i jeden dźwięk (także w ciszy nocnej),
  potem żółta; tryb automatyczny bez harmonogramów → zielona. Test sygnalizacji z panelu: dźwięk i kolory
  czerwony, zielony, niebieski, biały.
- Token API `test` utworzony w panelu. `curl.exe` z `Authorization: Bearer` → `GET status` 200 (`fw_version
  0.3.0-dev`, `confirmation: register_only` dla wyjść). Po RESET (nowy `boot_id`, `uptime_s: 5`) token nadal
  działa. Po odwołaniu w panelu → `{"error":"unauthorized"}`.
- Po RESET `time.valid: true` po 5 s: RTC miał zasilanie przez reset przyciskiem (`reset_reason: poweron`).
- Drugi token `test2`: `PUT config` z tokenem zmieniający `inputs[0].function` ze `stop` na `none` →
  `{"error":"session_required","message":"local admin session required for: inputs"}` (poprawka audytu A-1
  działa na płytce). Po zmianie hasła w panelu ten sam token → `{"error":"unauthorized"}`.
- Nie sprawdzono: czy w NVS nie ma jawnego tokenu (wymaga odczytu partycji `nvs` przez esptool).

**HIL-12, STOP pod obciążeniem HTTP** (sterownik 0.3.0-dev, cisza nocna, MQTT połączone z brokerem produkcyjnym):
- Obciążenie: serwer w LAN, skrypt w katalogu tymczasowym sesji (nie w repozytorium), 5 równoległych połączeń
  przez 300 s, tylko odczyty bez tokenu (`GET info`, `GET /`, `GET status` → 401). Wynik: około 66 zapytań/s,
  18 493+ odpowiedzi w 280 s, 0 błędów HTTP i 0 nieudanych połączeń, p50 około 75 ms, p95 80–92 ms, maksimum 134 ms.
- W trakcie obciążenia: STOP z panelu → „Zatrzymano wszystko (6 ms)”, `last_stop_latency_ms: 0`; STOP przez
  zwarcie DI1 i STOP z HA (`mqtt.commands` 0 → 1) — K1 wyłączony bez zauważalnego opóźnienia (obserwacja właściciela).
  Panel działał płynnie.
- Diagnostyka po teście: `heap_min_free: 143516` (bez obciążenia 256 040), `alloc_failures: 0`, `largest_block:
  176128`, `history.dropped/write_errors/torn_records: 0`, `tca9554_errors: 0`, `signal_errors: 0`,
  `mqtt.publish_failures: 0`, `event_gaps: 0`, `outbox_full: 0`.
- Nie sprawdzono: obciążenia MQTT i burzy broadcastów w LAN, czasu zwolnienia styków.

**HIL-22, etap 1: serwer GardenControl ↔ sterownik przez REST** (serwer w Dockerze na hoście z repozytorium,
obraz `gardencontrol-server:0.3.0-dev`, MQTT serwera nadal na wewnętrznym brokerze symulatora; sterownik
0.3.0-dev z MQTT na brokerze produkcyjnym):
- Token `gcserver` utworzony w panelu sterownika. „Dodaj sterownik” z ręcznym ID `gc-3ac4e3`, adresem
  `http://<IP sterownika>` i tokenem: przyjęty, sterownik `online`, rozbrojony, sekcje widoczne.
- Log serwera: `GET status` co około 6 s, odpowiedzi 200. Start sekcji przy rozbrojonym sterowniku → `409 Conflict`
  (sterownik odrzuca). `POST arm` → 200, start i stop sekcji 1 i 2 → 200, `POST stop` → 200.
- Obserwacja właściciela: K1 klika przy starcie z serwera, STOP z serwera wyłącza go od razu. Po odłączeniu
  zasilania sterownika serwer pokazuje `offline`, po podłączeniu wraca `online`.
- Praca bez serwera (za zgodą właściciela `docker compose stop server`, tylko kontener `server`): w panelu lokalnym
  uzbrojenie, sekcja K1 i STOP działają, STOP od razu. Po `docker compose start server`: `healthy`, `/api/health` →
  `ok`, serwer od razu pobiera `config` i `status` sterownika (200).

**HIL-16, zapis historii do flash a STOP** (sterownik 0.3.0-dev, token `hil16` tylko na PC właściciela):
- Pętla PowerShell przez 3 min: `POST arm {"mode":"manual"}` i `POST disarm {}` na zmianę, około 4 polecenia/s
  (poniżej limitu 5/s). Wynik: 591 × 200, 11 × 409 (uzbrojenie odrzucone w trakcie STOP / zwartego DI1).
  Historia: `newest_seq` 1584 → 2684, czyli około 1100 zdarzeń i kilkadziesiąt kasowań sektora 4 KB.
- W trakcie: kilka STOP z panelu, „około 4 ms”, `last_stop_latency_ms: 0`; zwarcie DI1 działa.
- Po teście: `uptime_s: 744`, `reset_reason: poweron` (bez resetu TWDT w trakcie), `history.queued/dropped/
  write_errors/torn_records: 0`, `alloc_failures: 0`, `tca9554_errors: 0`.
- **MQTT pod burzą zdarzeń:** `outbox_full: 1435`, `publish_failures: 1050`, `events_published: 953`,
  `event_gaps: 0`. To przeciwciśnienie z założenia: kolejka transportu (64 wiadomości) i outbox esp-mqtt (32 KB)
  są pełne, a zdarzenie wraca do kolejki przy następnym przebiegu (`mqtt_bridge.cpp`). `event_gaps: 0` oznacza, że
  w strumieniu `event` nie było luki. Licznik `publish_failures` liczy więc ponowienia, a nie utracone wiadomości.
  Do backlogu: nazwa i opis licznika w API.md, żeby nie sugerował utraty.
- **Pamięć:** `heap_min_free: 93936` (bez obciążenia 256 040, przy samym HTTP 143 516), `largest_block: 139264`.
  Zapas jest, ale maleje przy burzy zdarzeń z zapełnionym outboxem MQTT. Do backlogu: test łączny (HTTP + burza
  zdarzeń + MQTT) i ewentualnie mniejszy limit outboxu.

**HIL-14, karta microSD a start** (sterownik 0.3.0-dev, który karty nie obsługuje):
- `flash_id` z 2026-12-12: `Flash voltage set by eFuse to 3.3V`. Napięcie VDD_SPI ustala eFuse, więc stan GPIO45
  (pin karty i pin strapping) nie zmienia napięcia flash przy starcie.
- Obserwacja właściciela: z włożoną kartą płytka startuje normalnie, a panel działa.
- Log startu z kartą: `rst:0x15 (USB_UART_CHIP_RESET),boot:0x1b (SPI_FAST_FLASH_BOOT)`, `SPI Flash Size : 16MB`,
  `App version: 0.3.0-dev`, `gc.board: reset=usb relays=1 inputs=1 rtc=1/0 nvs=1 led=1 buzzer=1`, `config load: ok rev=5`.
  Bez karty wszystkie dotychczasowe starty miały `boot:0x1a`. Z kartą ustawia się najmłodszy bit rejestru strapping.
  Interpretacja, do potwierdzenia w TRM: to GPIO45 (VDD_SPI) podciągnięty przez kartę. Ignoruje go eFuse
  (`Flash voltage set by eFuse to 3.3V`), więc start jest poprawny.
- Właściciel: kolejne starty z kartą (RESET, odłączenie zasilania) i wyjęcie karty w trakcie pracy bez wpływu.
- Przy okazji w logu: przed linkiem Ethernet klient MQTT próbuje się połączyć (`connect() error: Host is
  unreachable`), a po uzyskaniu IP łączy się po około 4 s. Nieszkodliwe. Do backlogu: start MQTT dopiero po IP.
- Obsługa karty (wykrywanie, zapis) to P1, niezaimplementowana.

**HIL-07, awaria I2C** (commissioning 0.3.0-dev z `f08bd23`, polecenie `i2c_fault`: uchwyt TCA9554 przestawiony
na nieobecny adres 0x27, więc każda transakcja kończy się NACK; ekspander i linie magistrali nietknięte):
- `i2c_fault 1 3000 CONFIRM`, 2 powtórzenia: `during fault: 30 attempts, all_off failed 30 (first: error),
  read_back failed 30 (first: error)`, `I2C errors counted: 90`, `recovery: address back ok, all_off ok, readback ok
  mask=0x00 OK`. Potem `relays` → wszystkie rejestry 0x00, `reinit=0`.
- Obserwacja właściciela: K1 załączony przez całe 3 s awarii, wyłącza się dopiero po odzyskaniu magistrali.
- Wniosek: przy awarii I2C sterownik przekaźników zgłasza błąd, a nie „wyłączony”, przekaźnika nie da się wtedy
  wyłączyć programowo (potwierdza potrzebę niezależnego odcięcia, jak przy HIL-04), a po ustąpieniu awarii
  sterownik sam wraca do pracy.
- Nie sprawdzono na płytce: reakcji obrazu sterownika (alarm krytyczny, stan wyjść UNKNOWN, blokada uzbrojenia).
  Ten przypadek pokrywają testy hosta i symulatora (`sim/fault`). Awarii elektrycznej (linia zwarta do masy,
  zakłócenia) nie symulowano.

### Sesja stołowa 2 — 0.4.0-dev, 2026-12-13

Obraz sterownika `dist/0.4.0-dev` (commit `cc89b97`) wgrany przez USB bez czyszczenia NVS: hasło, konfiguracja
i tokeny zachowane. Antena na U.FL, zasilanie tylko z USB, zawory odłączone.

**Po wgraniu (Ethernet):** `fw_version` 0.4.0-dev, `memory.psram.size` 8 388 608 B (wolne około 8,36 MB),
`internal_free` 202 KB, `internal_min_free` 140 KB, `alloc_failures` 0, `running_partition` `ota_0`.

**HIL-27, Wi-Fi:**
- Tryb `both`: Wi-Fi połączone (WPA2 według właściciela), kanał 6, RSSI −53 dBm, Ethernet równolegle.
  `internal_min_free` z Wi-Fi 109 KB.
- Wyjęcie kabla LAN w trybie `both`: panel przez adres Wi-Fi i STOP działają, sterownik online w serwerze,
  MQTT bez ponownego łączenia (`connects` 1), zdarzenia bez luk. SNTP zsynchronizowany.
- Wyłączenie punktu dostępowego: płytka połączyła się ponownie sama (obserwacja właściciela; licznik `reconnects`
  nie został odczytany).
- Tryb `wifi` (bez kabla, po restarcie): panel, serwer i STOP działają.
- Restart po otwarciu monitora portu: `reset_reason` `usb` (reset przez USB przy podłączaniu monitora), nie brownout.
  Resetów brownout nie zaobserwowano.

**HIL-26, aktualizacja z panelu (System → Aktualizacja firmware):**
1. Sterownik uzbrojony → odmowa (`must_disarm`).
2. Obraz commissioning → odmowa (obraz tylko przez USB).
3. Obraz sterownika z błędną sumą SHA-256 → odmowa (suma niezgodna).
4. Poprawny obraz 0.4.0-dev z sumą z `SHA256SUMS`: wysyłanie około 3 s (ruch przez Ethernet, tryb `both`),
   restart (`reset_reason` `sw`), `running_partition` `ota_1`, `pending_verify` `true`; po 60 s `ota_confirmed`
   w Historii, `pending_verify` `false`. Przekaźniki nie klikały.
- Ustalenie: po restarcie z nowego obrazu `internal_min_free` 40 748 B (wcześniej 109–140 KB), stałe po 148 s
  działania. Dołek przy starcie (Ethernet, Wi-Fi, MQTT i panel naraz), nie ubytek w czasie pracy. Do zbadania.
- Właściciel zamknął HIL-26 bez przypadków: przerwanie sieci i zanik zasilania w trakcie wysyłania, rollback obrazu,
  który się nie zatwierdza, wysyłka z GardenControl Server.
- Uzupełnienie: aktualizacja z GardenControl Server z wydania `v0.4.0-rc.1` (token z uprawnieniem `firmware`)
  działa (obserwacja właściciela).

### Sesja stołowa 3 — 0.4.0-rc.1, 2026-12-13

Zawory odłączone, zasilanie z USB, antena na U.FL. Dowód: zdarzenia i diagnostyka wklejone przez właściciela do
sesji Claude Code (adresy IP i MAC pominięte).

**Obraz testowy `dist/0.4.0-rc.1-bench` (ADR-036, `hw_status` `BENCH_TEST`), System → „Test awarii I2C”:**
- HIL-07, sterownik rozbrojony, awaria 10 s: ostrzeżenie „Błąd odczytu zwrotnego wyjść” (`readback_failed`),
  bez FAULT; po końcu awarii alarm ustąpił, normalna praca. Drugi test w trakcie pierwszego odrzucony.
- HIL-07, sekcja K1 ręcznie (120 s), awaria w trakcie: alarm `readback_failed`, po około 3 s alarm krytyczny
  „Brak odczytu wyjść podczas podlewania” (`readback_failed_while_on`), sekcja zatrzymana (`fault`, 26 s
  podlewania), alarm `output_unknown` (`after_fault`), tryb `fault`. **K1 pozostał załączony do końca awarii** —
  ekspander bez komunikacji trzyma stan wyjść i sterownik nie może go wyłączyć. Po powrocie I2C: K1 wyłączony,
  `outputs_recovered`, alarmy ustąpiły; po „Potwierdź wszystkie” tryb `disarmed` (`fault_cleared`), ponowne
  uzbrojenie i start sekcji działają.
  Wniosek dla bezpieczeństwa: przy awarii I2C zawór może zostać otwarty do czasu odzyskania magistrali; programowo
  nie da się tego obejść. Zabezpieczeniem jest niezależne odcięcie zasilania zaworów (ADR-031, SAFETY.md).
- HIL-25, alarm krytyczny bez potwierdzenia: 3 krótkie sygnały, powtórka po 10 min, potwierdzenie wycisza
  (obserwacja właściciela).
- `POST bench/i2c_fault` z tokenem API → `403 session_required`.

**Obraz wydania `v0.4.0-rc.1` (po powrocie z obrazu testowego, `ota_1`):**
- HIL-17: `diagnostics` odczytane: `history.torn_records` 0, `write_errors` 0, `alloc_failures` 0,
  `hardware.relays_ok` true, `tca9554_errors` 0, `modbus.enabled` false.
- HIL-27 po obciążeniu panelu (tryb `both`, 227 s): `wifi.reconnects` 0, RSSI −52 dBm,
  `internal_min_free` 109 332 B, PSRAM wolne 8 334 548 B, `mqtt.publish_failures` 0, `event_gaps` 0.
  Dołek 40 KB z sesji 2 nie powtórzył się po tej aktualizacji (`internal_min_free` 109 KB od 23 s działania).
- HIL-09: krótkie zwarcie DI odfiltrowane; wejście z funkcją `rain` pokazuje „mokro”. Ręczny start programu przy
  aktywnym deszczu ruszył — zgodnie z SAFETY.md (deszcz pomija tylko starty z harmonogramu).
- HIL-03: miernik ciągłości COM–NO: obwód rozwarty przez cały start.
- HIL-01: moduł ESP32-S3-WROOM-1U (wersja ze złączem U.FL), napis PCB „ESP32-S3-POE-ETH-8DI-8RO”, rewizji PCB
  nie nadrukowano.
- HIL-24: w trybie FAULT (test awarii I2C) dioda czerwona, szybko migająca.
- HIL-09: wejście deszczu aktywne, sterownik w trybie automatycznym, start programu z harmonogramu nie nastąpił
  (przekaźnik nie załączył się).
- HIL-18/22, broker produkcyjny HA: wysłanie wiadomości retained i restart — „poszło” (właściciel). Właściciel
  zamknął HIL-18 jako zaliczony bez odczytu `mqtt.rejected_retained`.
- HIL-25: STOP z panelu w trakcie sygnału brzęczyka, `last_stop_latency_ms` 0.
- HIL-21: zrzut NVS przez `esptool read_flash 0x9000 0x20000`, przeszukany lokalnie skryptem PowerShell (token
  i hasło wpisane tylko na komputerze właściciela): fragment tokenu (16 znaków po `gct_`) — brak, hasło panelu —
  brak. Plik zrzutu usunięty po teście.
- HIL-10: pomiar ciągłości bez zasilania: nóżka 37 (RSTn) W5500 połączona z wyprowadzeniem IO39 modułu
  (obserwacja właściciela).
- HIL-23: serwer w LAN z `GC_REST_POLL_S=1` (po teście przywrócone 5 s). Odczyty diagnostyki przy `uptime_s` 145,
  334 i 2310: `internal_free` 171 163 → 170 943 → 169 919 B, `internal_min_free` 109 200 B przez cały test,
  `heap_min_free` 8 424 156 B bez zmian, `alloc_failures` 0, `publish_failures` 0, `event_gaps` 0,
  `history.dropped` 0, `command_queue_dropped` 0, `last_stop_latency_ms` 1, `wifi.reconnects` 0, `link_changes`
  1 → 3 (wyjęcie kabla LAN). Serwer: zdarzenia 5353–5399 kompletne, w logach brak błędów i przekroczeń czasu.
  Ruch serwer ← sterownik około 35 pakietów / 10 s (zgodne z odpytywaniem co 1 s; pomiar pośredni).
- Obserwacja: `rtc_valid_at_boot` false po odłączeniu USB — oczekiwane bez baterii RTC (HIL-11); czas z SNTP.
- Obserwacja: po każdym starcie numer zdarzeń przeskakuje o 128 (`HistoryStore::kQueueMax`,
  `controller_app.cpp`), żeby nie użyć ponownie numerów zdarzeń utraconych z kolejki zapisu. Serwer zapisuje to jako
  `history_gaps` `seq_gap` (po jednej luce na restart). To zachowanie zamierzone, nie utrata zdarzeń; do rozważenia
  oznaczanie takiej luki jako „restart” zamiast „brak zdarzeń”.
- HIL-24: jasność diody czytelna w każdych warunkach oświetlenia (obserwacja właściciela).
- HIL-11: właściciel zamknął jako zaliczony bez testu z akumulatorkiem RTC; bez baterii sterownik odrzuca czas RTC
  po zaniku zasilania i czeka na SNTP (zachowanie bezpieczne, potwierdzone w HIL-23).
- HIL-06, zasilacz regulowany na zaciskach zasilania, USB odłączone, bez obciążeń: 12 V — 100 mA w spoczynku,
  140 mA z K1. Obniżanie co 0,5 V z pracującą sekcją K1: praca do 4,5 V; poniżej K1 wyłączony, dioda miga na
  czerwono, brak kontaktu z siecią. Po podniesieniu do 4,5 V start: `reset_reason` `brownout`, rozbrojony, K1
  wyłączony, `history.torn_records` 0, konfiguracja zachowana. Przy 4,5 V około 2 min stabilnie, K1 przełączany
  zgodnie z poleceniami, panel responsywny. Krótkie zaniki (wyłączenie wyjścia zasilacza): K1 wyłączony, sterownik
  rozbrojony. 24 V: praca stabilna, bez grzania. Wniosek: przetwornica pracuje dużo poniżej dolnej granicy
  producenta (7 V); zalecane zasilanie 12 V lub 24 V DC, minimum według producenta 7 V.
- Ustalenie: w tym samym starcie (`brownout`, przy 4,5 V) `internal_min_free` spadł z 108 688 B (26 s) do 52 288 B
  (154 s); `heap_min_free` spadł o podobną wartość (około 56 KB), `alloc_failures` 0. Drugi taki dołek po
  40 KB z sesji 2; w HIL-23 (36 min) go nie było. Wi-Fi i lwIP już mogą przydzielać z PSRAM
  (`CONFIG_SPIRAM_TRY_ALLOCATE_WIFI_LWIP=y`).
  Przyczyna (analiza kodu i pomiar na hoście): strona `GET history?limit=100`, którą panel pobiera po zalogowaniu,
  a serwer przy uzupełnianiu historii, to drzewo cJSON z około 2300 małych przydziałów — szacunkowo 70 KB drzewa
  i około 100 KB w szczycie z serializacją na ESP32. Przydziały poniżej `CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL`
  (16 KB) szły do wewnętrznej RAM. Poprawka: cJSON przydziela najpierw z PSRAM (`cJSON_InitHooks`,
  `controller_app.cpp`). Potwierdzone na płytce (`0.4.0-rc.2-dev`, aktualizacja z panelu, tryb `both`): po
  zalogowaniu, kilku stronach Historii i ponownym zalogowaniu `internal_min_free` 104 484 B bez zmian (63 s → 147 s),
  a `heap_min_free` spadł o około 44 KB (8 403 020 → 8 358 488 B) — dokumenty JSON trafiły do PSRAM;
  `alloc_failures` 0.

### Kontrola obrazów wydania `v0.4.0` — 2026-12-13

Obrazy pobrane z wydania GitHub `v0.4.0` (pre-release), sumy zgodne z `SHA256SUMS`, atestacja pochodzenia z
`release.yml` (commit `f76d19e`); paczka bez `CONFIG_GC_BENCH_FAULT_INJECT` i bez `CONFIG_GC_MODBUS_ENABLE`.
Wgrane przez USB bez czyszczenia NVS, zawory odłączone.

- Commissioning `gardencontrol-commissioning-0.4.0.bin` (SHA-256 `d36c462a…8b70da`): `info` — 0.4.0, I2C, ekspander,
  wejścia, RTC (`valid=1`), NVS OK, PSRAM 8 MB; `relays` — wszystkie wyłączone (`0x00`) po starcie;
  `relay_pulse 1 500 CONFIRM` ×2 — odczyt w trakcie `0x01`, po `0x00`.
- Sterownik `gardencontrol-controller-0.4.0.bin` (SHA-256 `32f20b56…de05a`): `fw_version` 0.4.0, `ota_0`,
  `pending_verify` false; logowanie, uzbrojenie, sekcja K1, STOP, pulsacja diody, wersja w GardenControl Server —
  działają (właściciel). Diagnostyka: `alloc_failures` 0, `internal_min_free` 109 388 B, `torn_records` 0,
  `tca9554_errors` 0, Wi-Fi i Ethernet (tryb `both`), MQTT połączone, `event_gaps` 0.
- Raport bramki: `docs/hil-reports/0.4.0.json` (`check_hil_report.py`: 26 testów PASS, HIL-04 ACCEPTED, obrazy
  zgodne z wydaniem).


### Kontrola obrazów wydania `v0.4.1` — 2026-12-14

Obrazy z wydania GitHub `v0.4.1` (pre-release, commit `ce1d685`): wszystkie pliki zgodne z `SHA256SUMS`, atestacja
pochodzenia paczki firmware poprawna (`gh attestation verify`), `sdkconfig` obu obrazów bez
`CONFIG_GC_BENCH_FAULT_INJECT` i bez `CONFIG_GC_MODBUS_ENABLE`. Zmiany względem 0.4.0 (`git diff v0.4.0 v0.4.1`)
dotyczą tylko raportowania statusu sprzętu (ADR-037); kod sterowania bez zmian. Zawory odłączone.

- Sterownik `gardencontrol-controller-0.4.1.bin` (SHA-256 `16656490…c12827`): w diagnostyce z płytki
  `fw_version` 0.4.1 i `build` `elf:bb91979aa` — zgodny z hashem ELF w opisie aplikacji obrazu wydania
  (`bb91979aa1d9…`); `running_partition` `ota_1`, `pending_verify` false; `hw_status` `HIL_VALIDATED`,
  `hil_report` 0.4.0 (ADR-037 działa na płytce).
- Praca bez restartu od włączenia zasilania 2026-12-13 około 21:52 do odczytu diagnostyki po 10 h 29 min
  (`uptime_s` 37 765, `reset_reason` `poweron`). Historia zdarzeń (`GET history?since=6900`, seq 6912–6956):
  - po starcie wyjścia wyłączone i alarm `time_invalid` (RTC bez baterii, jak w HIL-11); czas z SNTP po 34 s,
    alarm skasowany; uzbrojenie (`auto`) z panelu;
  - test ręczny sekcji 1–8 po 60 s z kolejki (21:54–22:02): czasy pracy 60,005–60,028 s, przerwy między
    sekcjami 2,046–2,050 s (`gap_s` 2), każde `zone_stopped` przed następnym `zone_started`;
  - program 1 z harmonogramu 2026-12-14 06:20:00 (start o pełnej minucie): 6 kroków po 100 s (sekcje 1, 8, 2,
    4, 6, 3), czasy pracy 100,012–100,050 s, przerwy 2,046–2,050 s, koniec 06:30:10 (`completed`).
- Diagnostyka po cyklu (`GET diagnostics`): `alloc_failures` 0, `internal_free` 172 799 B, `internal_min_free`
  104 484 B (HIL-27 po obciążeniu: 109 KB), PSRAM wolne 8 342 660 B; `tca9554_errors` 0, `signal_errors` 0,
  `command_queue_dropped` 0; tryb sieci `both`: `link_changes` 1, Wi-Fi `reconnects` 0, RSSI −41 dBm; MQTT
  `connects` 1, `events_published` 43 (45 zdarzeń tego uruchomienia, z czego 2 w pierwszych 0,3 s przed startem
  MQTT), `publish_failures` 0, `event_gaps` 0; historia `write_errors` 0, `torn_records` 0, `dropped` 0.
- Commissioning `gardencontrol-commissioning-0.4.1.bin` (SHA-256 `048b1663…378440`): nie uruchomiony na płytce —
  zamknięte decyzją właściciela (2026-12-14). Jedyna zmiana względem obrazu 0.4.0 sprawdzonego na płytce to tekst
  linii `status:` w poleceniu `info` (`commissioning.cpp`).
- Raport bramki: `docs/hil-reports/0.4.1.json` — wyniki HIL-01…HIL-27 przeniesione z 0.4.0 z tymi samymi
  wyjątkami (HIL-04 ACCEPTED, HIL-13 poza zakresem); `check_hil_report.py` na pobranych zasobach: 26 testów PASS,
  HIL-04 ACCEPTED, obrazy zgodne z wydaniem.

### MQTT w czasie podlewania — 0.5.0-rc.1 i 0.5.0-rc.3, 2026-12-15

Zawory odłączone. Dowód: baza GardenControl Server (`events`, `received_at` − `utc` = opóźnienie od czasu sterownika
do zapisu w serwerze; zdarzenie bez `boot_id` serwer dociągnął przez REST) i diagnostyka wklejona przez właściciela
(adresy IP i MAC pominięte).

**Przed poprawką (0.5.0-rc.1, `build` z wydania), program z harmonogramu 6 × 100 s:** każde zdarzenie programu
w serwerze 25–30 s po czasie sterownika; trzy `zone_stopped` tylko przez REST; po `program_finished` serwer dalej
pokazywał „Program 1 — pracuje” (utracony retained `B/program/1/state`). Przyczyna i poprawka: ADR-044.

**HIL-31, po poprawce (0.5.0-rc.3, `build: elf:7e07ab192`, aktualizacja przez serwer, `ota_confirmed`):** program
z harmonogramu, 8 kroków podzielonych na 32 cykle Cycle & Soak z przeplataniem (sekcje 1–8, cykle po 150 s,
przerwy 5 s), 82 min. 67 zdarzeń programu (`program_queued` „8 steps 32 cycles” … `program_finished completed`),
wszystkie przez MQTT, opóźnienie 0–1 s. Po zakończeniu plakietka „pracuje” zniknęła od razu. Diagnostyka po
programie: `mqtt.connects` 1, `events_published` 73, `outbox_full`, `enqueue_failed`, `outbox_deleted`,
`publish_lost`, `publish_failures`, `event_gaps` = 0; historia bez błędów zapisu, `heap_min_free` 8 353 200 B,
`internal_min_free` 97 000 B. **Wynik: pass.**
- Obserwacja dla HIL-29 (bez wpisu wyniku): na płytce cykle tej samej sekcji nie szły bezpośrednio po sobie
  (sekcje 1/2, 3/4, … na zmianę), jeden `program_started` i `program_finished` na przebieg. Szybki test sekcji
  i wsiąkanie z zamkniętym zaworem głównym — do sprawdzenia w HIL-29.

### Dłuższa praca rc.3, aktualizacja do rc.4 — 2026-12-16

**0.5.0-rc.3, praca ciągła 36 h 46 min** (diagnostyka od właściciela, w tym czasie trzy programy z harmonogramu):
restart tylko po aktualizacji; `tca9554_errors`, `signal_errors`, `alloc_failures` = 0; historia bez błędów zapisu;
MQTT: `connects` 1, `events_published` 424, `outbox_deleted`, `publish_lost`, `publish_failures`, `event_gaps` = 0;
Ethernet i Wi-Fi bez ponownych połączeń. `internal_min_free` 96 576 B wobec 97 000 B po pierwszym programie dzień
wcześniej, więc bez śladu wycieku.

**Aktualizacja 0.5.0-rc.3 → rc.4, MQTT połączone:** 4 próby (22:50, 22:51, 22:53 z serwera, 23:00 z panelu), za każdym
razem `ota_started`, po 5–6 s reset `task_wdt`, start rc.3 rozbrojony, wyjścia wyłączone. Serwer pokazywał
`device_unreachable`. **MQTT wyłączone, 23:01, panel:** `ota_started` → `ota_applied` 9 s, restart `sw`, `ota_confirmed`
po 60 s. Przyczyna i poprawka: ADR-046, sprawdzenie w HIL-33.

**Obserwacja dla HIL-32 (bez wpisu wyniku), 0.5.0-rc.4, z historii zdarzeń:** przycisk uzbrojenia na DI8, STOP na DI1.
Sześć krótkich wciśnięć (poniżej 1 s) bez zmiany trybu, przytrzymanie → `mode_changed auto` (źródło `input`) po 1 s;
STOP rozbraja za każdym razem. Dioda, dźwięki, odmowa i pozostałe punkty czekają na opis właściciela.

**HIL-33, 0.5.0-rc.5 (`build: elf:a8b8621c1`), 2026-12-17, z historii zdarzeń serwera:**
- 00:04, rc.4 → rc.5, MQTT wyłączone, z serwera: przyjęty w 9 s, `ota_confirmed` po 60 s.
- 00:06, rc.5 → rc.5, MQTT włączone, z serwera: `ota_started` 00:06:31, `ota_applied` 00:06:41, restart `sw`,
  `ota_confirmed` 00:07:44, bez `task_wdt`. MQTT było połączone w trakcie wysyłania: `maintenance_on` i `ota_started`
  dotarły do serwera przez MQTT (z `boot_id`) w tej samej sekundzie. Firmware rc.3 w tych samych warunkach resetował się
  4 razy na 4 próby. **Wysyłka z serwera: pass.**
- Po aktualizacji sterownik uzbrojony przyciskiem (DI8, 00:07:34).
- 10:29, rc.5 → rc.6, MQTT włączone, z panelu sterownika: STOP z panelu w trakcie programu z harmonogramu (10:29:25,
  sterownik rozbrojony), `ota_started` 10:29:38 (1 236 176 B), `ota_applied` 10:29:49, restart `sw` 10:29:52,
  `ota_confirmed` 10:30:51, bez `task_wdt`. `maintenance_on`, `ota_started` i `ota_applied` dotarły przez MQTT
  (z `boot_id`) w 0–1 s; po restarcie MQTT połączone, zdarzenia znowu na żywo. **Wysyłka z panelu: pass. Wynik: pass.**

**HIL-32, 0.5.0-rc.4 i rc.5, 2026-12-16/17, cisza nocna (22:00–07:00), jasność nocna 25 %, dzienna 50 %:**
- Krótkie wciśnięcia nie uzbrajają, przytrzymanie uzbraja po 1 s (historia: 23:02:42, 00:07:34, 00:11:58). Sygnał
  uzbrojenia słyszalny w ciszy nocnej i poprawny (właściciel). Kolory trybów da się odróżnić (właściciel).
- Sterownik rozbrojony (STOP 00:11:04), zasilanie wyłączone, przycisk wciśnięty i trzymany przy włączeniu zasilania:
  start rozbrojony, bez uzbrojenia do puszczenia przycisku (00:11:53); następne przytrzymanie uzbroiło normalnie.
- Wcześniejsze włączenie zasilania z wciśniętym przyciskiem (około 00:10) po pracy w trybie automatycznym: tryb `auto`
  przywróciła opcja `power_loss.rearm` (`power_rearmed auto`, źródło `system`), nie przycisk.
- Odmowa: STOP wciśnięty, przycisk przytrzymany → 00:14:14 `command_rejected stop_input_active`, sterownik rozbrojony;
  czerwona, szybkie miganie, dwa długie dźwięki (właściciel).
- Ponowne przytrzymanie w automacie: 00:14:33 i 00:14:40 `info arm_button already_armed`, to samo potwierdzenie co przy
  uzbrojeniu (właściciel).
- Podlewanie: ręczny start sekcji 1 (00:15:06, bez zaworów) → dioda niebieska (właściciel). **Wynik: pass.**

**Obserwacja dla HIL-28 (bez wpisu wyniku), 0.5.0-rc.5:** zanik zasilania w `auto` bez podlewania → `power_rearmed auto`;
zanik zasilania po STOP → sterownik zostaje rozbrojony.

**HIL-29, 0.5.0-rc.7, 2026-12-17, bez zaworów, z historii zdarzeń serwera** (sekcje 1–7 na K1–K7, zawór główny na K8,
wyprzedzenie i opóźnienie 1 s, `gap_s` 5, korekta miesięczna wyłączona; wszystkie zdarzenia testów przez MQTT, opóźnienie 0 s):
- Szybki test 10 s: 18:41:02–18:42:12, sekcje 1–7 po kolei po 10 s, następna rusza w tej samej sekundzie, w której
  kończy się poprzednia, nigdy dwie naraz, `service_test_finished completed`.
- „Przerwij test” w trakcie sekcji 2 (18:48:53): `service_test_finished stopped`, sekcja wyłączona po 3 s, bez zmiany
  trybu (następny test ruszył o 18:49:16 bez ponownego włączania trybu serwisowego).
- STOP na DI1 w trakcie sekcji 1 (18:49:25): `service_test_finished stop_all`, `stop_all input_stop`, tryb
  `service` → `disarmed` w tej samej sekundzie.
- Program (sekcja 1 120 s, sekcja 2 60 s; `cycle_s` 60, `soak_s` 120) z przeplataniem, 18:49:49–18:53:51: sekcja 1 60 s,
  sekcja 2 60 s w czasie wsiąkania pierwszej, 56 s bez żadnej sekcji, sekcja 1 60 s; `completed`.
- Ten sam program bez przeplatania, 18:54:41–18:59:48: sekcja 1 60 s, 121 s wsiąkania bez żadnej sekcji, sekcja 1 60 s,
  sekcja 2 60 s; `completed`.
- Zawór główny (K8) nie ma zdarzeń w historii: jego praca i kolejność przekaźników według obserwacji właściciela
  („wszystko git”). Bez alarmów. **Wynik: pass.**

**HIL-30, 0.5.0-rc.7 (`build: elf:dcc450a22`), 2026-12-17, po HIL-29:**
- Sterownik rozbrojony o 19:03:36, ponad 4 min po ostatniej sekcji. Restart programowy przez ponowne wgranie rc.7
  z serwera przy połączonym MQTT: `ota_started` 19:08:00, `ota_applied` 19:08:11, `boot sw` 19:08:13, `ota_confirmed`
  19:09:13. Liczniki takie same jak przed restartem (właściciel).
- Odcięcie zasilania: `boot poweron` około 19:15, sterownik rozbrojony jak przed wyłączeniem. Liczniki nadal takie same
  (właściciel; konkretnych wartości nie zapisano).
- Zerowanie z panelu w sesji hasła: sekcja 1 (19:16:25, `usage_reset zone`), wszystkie (19:16:59, `usage_reset all`);
  właściciel: zgodnie z oczekiwaniem. Odmowa dla tokenu API tylko w teście hosta (`tests/test_usage.cpp`).
- Diagnostyka po teście: `nvs_ok` true, historia bez błędów zapisu (`write_errors`, `dropped`, `torn_records` 0),
  `tca9554_errors` 0, `alloc_failures` 0, `internal_min_free` 107 988 B, MQTT bez utraconych wiadomości. **Wynik: pass.**

**HIL-28, 0.5.0-rc.7, 2026-12-17, bez zaworów, z historii zdarzeń serwera** (konfiguracja z HIL-29: K1 z zaworem głównym
na K8; limit wznowienia 5 min, sieć tylko Ethernet, RTC bez baterii; przed każdą próbą `auto` i sekcja 1 ręcznie na 300 s):
- Próba 1 (około 10 s bez zasilania): `interrupted poweron` po 60 s, `power_rearmed auto`, po SNTP (19:22:41)
  `power_resumed`, sekcja 1 jeszcze 240 s, `completed`. Razem 300 s.
- Próba 2 (około 6 min): `power_rearmed auto`, `power_resume_skipped expired` (408 s), K1 wyłączony.
- Próba 3 (RESET) pominięta, próba 4 (restart z panelu) usunięta — decyzje właściciela, uzasadnienie w tabeli.
- Próba 5: STOP z DI1 (19:39:06), potem zanik zasilania → `boot poweron`, rozbrojony, start sekcji odrzucony (`disarmed`).
- Próba 6: STOP wciśnięty przy włączeniu → `power_rearm_skipped stop_input_active`, `power_resume_skipped not_armed`;
  po puszczeniu STOP (19:42:36) sterownik dalej rozbrojony.
- Próba 7: start bez kabla LAN → `power_rearmed auto`, `power_resume_skipped time_unknown`; czas z SNTP dopiero
  o 19:56:02, po włożeniu kabla, sekcja nie ruszyła.
- Próba 8, dwa spadki napięcia z zasilacza: `boot brownout` (19:43:30 i 19:44:27), alarm `reset_abnormal brownout`, czas
  ważny od razu po starcie, `power_rearmed auto`, `power_resumed`. Pierwszy spadek po około 20 s podlewania → wznowienie na
  300 s, drugi → na 270 s (zapis postępu co 30 s); podlewanie zakończone przez STOP o 19:45:33.
  **Niezgodność z oczekiwaniem:** przy powrocie napięcia przekaźniki włączają się na chwilę, wyłączają i dopiero potem
  sterownik zaczyna pracę — tylko te, które pracowały przed spadkiem, żadne inne (właściciel). Czasu nie zmierzono, próby
  nie powtarzano. Prawdopodobna przyczyna: TCA9554 nie traci stanu przy płytkim spadku, więc cewki wracają do ostatniego
  polecenia, dopóki firmware nie wyłączy wyjść (rozdz. 3).
- Próba 9 (obie opcje wyłączone): `interrupted poweron`, sterownik rozbrojony, K1 wyłączony.
- **Wynik: pass** z ograniczeniem z próby 8 przyjętym przez właściciela (ADR-050).

**Korekta miesięczna (ADR-048) na płytce, 0.5.0-rc.6, 2026-12-17, z historii zdarzeń serwera:** program 2 z harmonogramu
o 12:00:00, 8 kroków po 600 s, grudzień 10 % → każda sekcja 60 s, `completed` o 12:08:35.

**Praca ciągła 0.5.0-rc.7, 2026-12-17 20:12 – 2026-12-19 10:02 (37 h 49 min, dwie noce), z bazy serwera:** bez restartu
(jeden `boot_id`), MQTT połączone do końca, zdarzenia na żywo z opóźnieniem 0–1 s, bez luk w historii po starcie
i bez nowych alarmów poza `time_invalid` przy starcie (RTC bez baterii), skasowanym po SNTP.
- Programy 2026-12-17: program 4 trzy razy (20:45 i 22:28 z harmonogramu, 20:54 z panelu) po 7 sekcji, każda 30–65 s,
  `completed`; program 2 z panelu (Cycle & Soak, 16 cykli) zatrzymany ręcznie po 19 min. Każda sekcja zgodnie z planem.
- Wejście deszczu (DI2) aktywne od 22:29:45: sześć następnych startów z harmonogramu pominiętych
  (`program_skipped rain`). Trwający program 4 dokończył pracę, bo deszcz blokuje w 0.5.0 tylko start.
- Diagnostyki (`GET diagnostics`) z tego okresu nie odczytano.

### Kontrola obrazów wydania `v0.5.0` — 2026-12-19

Obrazy z wydania GitHub `v0.5.0` (pre-release, commit `5ab9224`): pliki zgodne z `SHA256SUMS`, atestacja pochodzenia
z `release.yml` poprawna, `sdkconfig` obu obrazów bez `CONFIG_GC_BENCH_FAULT_INJECT` i bez `CONFIG_GC_MODBUS_ENABLE`. Względem
0.5.0-rc.7 zmieniły się numer wersji i status sprzętu (ADR-051). Właściciel wykonał próbę zdalnie, bez obserwacji
przekaźników i diody, zawory odłączone; czasy i zdarzenia z bazy serwera, diagnostyka od właściciela.

- Aktualizacja rc.7 → 0.5.0 przez serwer przy połączonym MQTT: STOP i rozbrojenie 10:53:46, `ota_started` 10:53:52
  (1 240 880 B), `ota_applied` 10:54:02, `boot sw` 10:54:05 (rozbrojony, wyjścia wyłączone), `ota_confirmed` 10:55:05,
  bez `task_wdt`.
- Sterownik `gardencontrol-controller-0.5.0.bin` (SHA-256 `23da9877…2aeb674`): `fw_version` 0.5.0, `build`
  `elf:54f61bb79` zgodny z hashem ELF obrazu wydania, `ota_0`, `pending_verify` false, `hw_status` `HIL_VALIDATED`,
  `hil_report` 0.5.0-rc.7 (ADR-051 działa na płytce).
- Uzbrojenie z panelu, sekcja 1 ręcznie, STOP po 10 s: sekcja wyłączona i sterownik rozbrojony w tej samej sekundzie.
- Program 1 z harmonogramu, 10:57:00–11:02:25: sekcje 1, 8, 2, 4, 6, 3 po 50 s, przerwy 5 s, `completed`. Wszystkie
  zdarzenia przez MQTT z opóźnieniem 0 s.
- Diagnostyka po programie (506 s od startu): `alloc_failures`, `tca9554_errors`, `signal_errors`, `write_errors`,
  `torn_records`, `dropped` 0; MQTT `connects` 1, `outbox_deleted`, `publish_lost`, `publish_failures`, `event_gaps` 0;
  Ethernet i Wi-Fi połączone, bez ponownych połączeń. `internal_free` 162 079 B, `internal_min_free` 86 636 B: mniej niż
  w rc.3 (97 000 B, też tryb `both`), zapas wystarczający, do obserwacji przy dłuższej pracy.
- Commissioning `gardencontrol-commissioning-0.5.0.bin` (SHA-256 `dd1b54b6…0aa9b99`): nie uruchomiony na płytce.
- Raport bramki: `docs/hil-reports/0.5.0.json`; `check_hil_report.py` na pobranych plikach wydania: zaliczony.

### RS485 bez modułu — `v0.6.0-rc.1` — 2026-12-19
- Sterownik `gardencontrol-controller-0.6.0-rc.1.bin` (SHA-256 `d5ec59a9…ececa329`): `build` `elf:e8c7a5fda` zgodny z hashem
  ELF obrazu, `ota_1`, `pending_verify` false, `hw_status` `UNVERIFIED_HARDWARE` (HIL-34 otwarty), `reset_reason` `sw` po
  aktualizacji. Diagnostyka właściciela 1250 s od startu, moduł niepodłączony.
- Magistrala włączona (9600 8N1): `bus` `ok`, więc port UART się otworzył. Wyszukiwanie 1–247 zakończone: nic nie
  znaleziono, `garbled` 0, sterownik pracuje dalej bez restartu (HIL-34, punkt 7).
- `echo` false: odbiornik nie zwrócił żadnej z wysłanych ramek, a niepodłączona linia nie daje zakłóceń. Samo nadawanie
  i odbiór potwierdzi dopiero moduł (HIL-34, punkty 1–6).
- `internal_free` 154 723 B, `internal_min_free` 77 916 B: o 7,4 i 8,7 KB mniej niż w 0.5.0 (162 079 i 86 636 B); zadanie
  `gc_rs485` ma 4 KB stosu, do tego dochodzi sterownik UART. `alloc_failures`, błędy I2C, historii i MQTT: 0.

### RS485 z modułem i czujnikiem ciśnienia — 2026-12-19
Dowód: wiadomości i zdjęcia właściciela, baza serwera. Od 0.6.0-rc.3 także diagnostyka z panelu.
- Moduł Waveshare Modbus RTU Analog Input 8CH, „V3” / PCB „Rev 3.0”, wersja zwykła (opis w `HARDWARE.md`): wykryty przez
  sterownik. Nadawanie i odbiór RS485 działają.
- Czujnik ciśnienia 0–16 bar, 4–20 mA, na wejściu 1: 3,98 mA bez ciśnienia, oczekiwane 4,00 mA.
- Potem `v0.6.0-rc.3` z lokalnego builda (commit `2c320e8`, przed publikacją), wgrany z panelu: `ota_confirmed`
  17:58:22, `fw_version` z bazy serwera 0.6.0-rc.3. Konfiguracja z bazy serwera: moduł pod adresem 1, 9600 8N1, czujnik
  na wejściu 1, 0–16 bar, korekta 0.
- Ciśnienie w zamkniętej rurze, elektryczna pompka z manometrem (dokładność nieznana): pompka 1,6 bar, sterownik 1,61 bar.
  Wcześniej ok. 3 bar, według właściciela też zgodnie, bez zapisanej wartości ze sterownika.
- Diagnostyka 385 s od startu: `build` `elf:8ce93023b` zgodny z hashem ELF lokalnego obrazu, `ota_1`, `pending_verify`
  false. RS485: moduł pod adresem 1, oprogramowanie 2.10, `online`, zakres 0–20 mA na wszystkich wejściach; 379 zapytań,
  379 odpowiedzi, `timeouts`, `crc_errors`, `bad_replies`, `exceptions` i `failed_polls` 0; `echo` false. Wejście 1:
  3,959 mA, pozostałe 0. `alloc_failures`, błędy I2C, historii i MQTT: 0.
- `internal_free` 154 327 B, `internal_min_free` 71 120 B: o 6,8 KB mniej niż w 0.6.0-rc.1 bez modułu (77 916 B), do obserwacji.
- HIL-34: punkty 1 i 2 zgodne z oczekiwaniem; punkt 3 wymaga co najmniej 10 min, punkty 4–6 nieopisane.
- `0.6.0-rc.4` z lokalnego builda (commit `cf892ff`), wgrany z panelu: właściciel przeniósł moduł przyciskiem „Nadaj wolny
  adres”. W konfiguracji odczytanej przez serwer moduł ma adres 2, czujnik też wskazuje adres 2, korekta zera 38 mbar,
  a odczyty `ok` napływają, więc moduł odpowiada pod nowym adresem (HIL-34, punkt 8; zostaje sprawdzenie po zaniku
  zasilania modułu).
- Serwer 0.6.0-rc.1 na serwerze domowym: baza przeszła ze schematu 2 na 3 bez utraty danych, pierwsze minuty ciśnienia
  zapisane z prawdziwego sterownika przy połączonym MQTT.

### Aktualizacja do 0.6.0-rc.5 z czujnikiem ciśnienia (HIL-37, punkt 1) — 2026-12-19
- Wgrane z panelu przez właściciela (`ota_started` 20:57, obraz 1 306 848 B, lokalny build), `ota_confirmed` o 20:58. Źródło: baza
  serwera domowego (0.6.0-rc.1), odczyt bez zmian w bazie.
- Czujnik ma nadal numer 1, moduł 2, wejście 1, skalę 0–16 bar i korektę 0,038 bar; sekcje (8) i programy (4) zostały.
- Ciśnienie zapisywane przed i po restarcie bez skoku: 1,92 bar (20:56), 1,81 (20:57), 1,71 (20:58). Sterownik był niedostępny 14 s.
- Ciśnienie spadało przez cały czas o ok. 0,1 bar na minutę, także przed aktualizacją (3,23 bar o 20:44, 1,62 bar o 20:59). Przyczyna
  po stronie układu z rurą nieustalona.

### Własna skala, alarm i utrata modułu — `0.6.0-rc.5` — 2026-12-19 (HIL-37, HIL-34 punkt 3, HIL-36 punkt 6)
Wykonał właściciel z panelu, bez zmian w okablowaniu („wszystko działa”). Godziny z historii zdarzeń w bazie serwera domowego.
- **Alarm:** próg górny na czujniku ciśnienia, po napompowaniu `sensor_high` „#1 Ciśnienie wody” o 21:04:06, zgłoszony raz.
- **Utrata modułu:** prędkość magistrali zmieniona i przywrócona (zapisy konfiguracji 21:04:50 i 21:05:08). Alarm trwał dalej i się
  nie powtórzył, odczyty wróciły same.
- **STOP przy aktywnym alarmie:** sekcja 1 włączona o 21:05:26, STOP o 21:05:41, zamknięta w tej samej sekundzie.
  `last_stop_latency_ms` nieodczytane: licznik zeruje się po restarcie.
- **Własna skala na AI1:** od 21:06:47 do 21:07:18, potem z powrotem ciśnienie z korektą 0,038 bar. Wartość sprawdzona przez
  właściciela, liczb nie zapisano. Alarm skończył się o 21:06:47 przez zmianę typu czujnika, przy ok. 3,9 bar, a **nie** przez powrót
  poniżej progu.
- **Wejście bez czujnika:** „Wilgotność gleby” na AI2, w module 0 µA: brak sygnału, bez alarmu.
- **Restart** (`poweron`, 21:08): oba czujniki i korekta zachowane. `rtc_valid_at_boot` false jak przy wcześniejszych zanikach zasilania
  (brak baterii RTC), czas z SNTP.
- **Diagnostyka po 20 min 37 s, dwa czujniki:** RS485 1196 z 1196 zapytań bez błędu; `rs485_stack_min_free` 2524 B z 4096;
  `alloc_failures` 0; MQTT bez utraconych wiadomości. `internal_free` 153 967 B, `internal_min_free` 69 628 B: o 1,5 KB mniej niż
  w 0.6.0-rc.3 (71 120 B), dalej do obserwacji.
- Pod koniec prądowi 5,106 mA odpowiada 1,144 bar; serwer zapisał w tym czasie średnio 1,16 bar przy spadku ok. 0,1 bar na minutę.
- **Koniec alarmu:** próg dolny na czujniku ciśnienia, `sensor_low` zgłoszony o 21:28:53 i zakończony o 21:29:05 po napompowaniu, bez
  zmiany konfiguracji w tym czasie (HIL-37, punkt 4).
- **Serwer domowy zaktualizowany do 0.6.0-rc.2** (21:33, za zgodą właściciela, wcześniej kopia bazy): schemat 3 → 4, wszystkie
  przeniesione minuty ciśnienia zgodne z kopią, kontrola spójności bez błędów, odczyty zapisywane dalej bez przerwy.

### Deszcz przerywa program z harmonogramu — `0.6.0-rc.5` — 2026-12-19 (HIL-35, punkty 2 i 5)
Wykonał właściciel, bez zaworów; DI2 z funkcją `rain`, `rain.delay_s` 60. Godziny z historii zdarzeń w bazie serwera domowego.
- Program 4 (7 kroków) wystartował z harmonogramu o 22:05:00. Wejście deszczu aktywne od 22:05:45, w trakcie sekcji 1.
- Sekcja 1 skończyła się normalnie o 22:06:05, sekcja 8 ruszyła o 22:06:10. O 22:06:45, po 60 s deszczu, `zone_stopped` sekcji 8
  (34 z 65 s) i `program_finished`, oba z kodem `rain`. Pozostałe pięć sekcji nie ruszyło.
- Bez alarmu i bez zmiany trybu. Odliczanie biegnie dalej przy zmianie sekcji.
- Niesprawdzone: krótki deszcz (ok. 20 s), brak wznowienia po zwolnieniu wejścia, program uruchomiony ręcznie.

### Noc pracy — `0.6.0-rc.5` — 2026-12-20 (obserwacja, HIL-34 punkt 3)
Diagnostyka przekazana przez właściciela, 51 380 s (14 h 16 min) od startu. `build` `elf:73fb3cde3`, `ota_1`,
`pending_verify` false, `reset_reason` `poweron`.
- **RS485:** 50 395 z 50 395 zapytań bez błędu (`timeouts`, `crc_errors`, `bad_replies`, `exceptions`, `failed_polls` 0), `echo`
  false, moduł pod adresem 2 `online`.
- **Sieć i MQTT:** tylko Wi-Fi (`link_up` false, tryb `both`), RSSI -47 dBm, `reconnects` 0. MQTT: jedno połączenie, 92
  zdarzenia opublikowane, `event_gaps`, `publish_lost` i `publish_failures` 0.
- **Sprzęt i historia:** `tca9554_errors`, `signal_errors`, `dropped`, `write_errors` i `torn_records` 0. `rtc_valid_at_boot` false (brak
  baterii RTC), czas z SNTP. `oldest_seq` 129 przy `newest_seq` 14 330 i pojemności 7650 to nie nadpisanie: numeracja przeskakuje
  o 128 przy każdym starcie (`HistoryStore::kQueueMax`).
- **Wejście 1:** 3,983 mA, jak bez ciśnienia (3,98 mA 2026-12-19); manometr nieodczytany, więc to nie jest pomiar do HIL-36.
- **Pamięć:** `alloc_failures` 0, `rs485_stack_min_free` 2524 B bez zmian. `internal_free` 150 123 B i `internal_min_free` 66 780 B: o 3,8
  i 2,8 KB mniej niż po 20 min (153 967 i 69 628 B). Dwa odczyty nie rozstrzygają, czy to wyciek; potrzebny następny po
  dniu lub dwóch, bez restartu.

### Próbny start i powrót do poprzedniej wersji — `0.6.0-rc.7` — 2026-12-21 (HIL-38)
Wykonał właściciel, bez zaworów. Diagnostyka od właściciela, godziny z historii zdarzeń w bazie serwera domowego. `build` `elf:17f908554`
zgodny z lokalnym obrazem `dist/0.6.0-rc.7` (commit `8b82e68`).
- **Punkt 1, powrót:** `ota_applied` 18:10:25, start 0.6.0-rc.7 o 18:10:28, potem odcięcie zasilania. Po włączeniu 0.6.0-rc.5 z `ota_1`,
  `last_rejected_version` 0.6.0-rc.7, `pending_verify` false, `reset_reason` `poweron`. Wszystkie 8 sekcji i 4 programy na miejscu,
  Wi-Fi, MQTT i moduł RS485 wróciły same.
- **Zastrzeżenie do punktu 1:** 0.6.0-rc.5 wystartowała nie wcześniej niż o 18:10:56 i połączyła się z MQTT o 18:11:04. Przy przerwie około
  10 s nowa wersja działała więc około 20 s. Dawny kod zatwierdzał obraz dopiero po około 32 s (ADR-059), więc taka próba przeszłaby też
  przed poprawką, dlatego została powtórzona.
- **Punkt 1, powtórka:** ten sam obraz wgrany drugi raz, do `ota_1`. `ota_applied` 18:24:22, start 18:24:25, odcięcie zasilania na około
  10 s (tyle mówiła instrukcja, przerwy nie zmierzono). Sterownik połączył się z MQTT o 18:25:32, czyli wystartował około 18:25:24, więc
  próbny start trwał 45–50 s: dłużej niż dawne 32 s i krócej niż 60 s. W historii nie ma dla niego `ota_confirmed`. Po włączeniu
  `running_partition` `ota_0`, `last_rejected_version` 0.6.0-rc.7, `pending_verify` false, `reset_reason` `poweron`. Obie partycje mają
  tę samą wersję, więc o powrocie świadczy partycja.
- **Punkt 2, podlewanie w czasie próby:** `ota_applied` 18:13:25, start 18:13:28, uzbrojenie z panelu 18:13:43, sekcja 1 na 300 s od
  18:13:47. `ota_confirmed` o 18:14:28, po 60 s, w trakcie podlewania. Koniec sekcji 18:18:47 z kodem `completed`, pełne 300 s. Bez
  restartu, bez `ota_rollback` i bez alarmu; `ota_0`, `pending_verify` false.
- **Pamięć i magistrala po 330 s:** `alloc_failures` 0, `internal_min_free` 79 812 B, RS485 325 z 325 zapytań bez błędu.
- **Zegar:** po odcięciu zasilania `rtc_valid_at_boot` false i alarm `time_invalid`, który zniknął po synchronizacji z siecią
  (18:11:05).

### Deszcz w trakcie programu — `0.6.0-rc.7` — 2026-12-21 (HIL-35)
Wykonał właściciel, bez zaworów; DI2 z funkcją `rain`, `rain.delay_s` 60, Program 4 (7 kroków) ze startem ustawionym na 18:30. Godziny
z historii zdarzeń w bazie serwera domowego.
- **Punkt 1, krótki deszcz:** program z harmonogramu od 18:30:00, wejście aktywne od 18:30:18 do 18:30:41 (23 s). Sekcja 1 podlewała
  dalej i skończyła się normalnie o 18:31:12, po pełnych 72 s.
- **Punkty 2 i 5, deszcz ponad 60 s:** wejście aktywne ponownie od 18:30:53. O 18:31:53, równo po 60 s, `zone_stopped` sekcji 8 (36
  z 72 s) i `program_finished`, oba z kodem `rain`. Krótki deszcz sprzed 12 s nie został doliczony. Bez alarmu i bez zmiany trybu.
- **Punkt 3, brak wznowienia:** wejście zwolnione o 18:33:01, nic nie ruszyło do 18:33:13, gdy właściciel uruchomił program ręcznie. To
  12 s zamiast 2 min z procedury. Właściciel zamknął punkt w tym zakresie (2026-12-21); brak wznowienia po przerwaniu sprawdza test
  hosta `tests/test_rain_interrupt.cpp`.
- **Punkt 4, program uruchomiony ręcznie:** start 18:33:13, wejście aktywne od 18:33:38. Sekcje 1 i 8 podlewały pełne 72 s, a sekcja 2
  ruszyła o 18:35:47, po ponad 2 min deszczu.

### Czujnik w Home Assistant — `0.6.0-rc.7` — 2026-12-21 (HIL-37, punkty 2, 5 i 8 bez przekładania przewodów)
Sprawdził właściciel, stany encji ze zrzutów ekranu; zmiany konfiguracji i odczyty z bazy serwera domowego.
- **Wartość:** ciśnienie w Home Assistant zgodne z panelem sterownika. Wartości nie zapisano.
- **Bez sygnału:** nowy czujnik „Wilgotność gleby” na wolnym wejściu pojawił się w Home Assistant jako „niedostępny”.
- **Usunięcie:** po usunięciu czujnika w panelu encja zniknęła.
- **Brak odpowiedzi modułu:** prędkość magistrali zmieniona na 38400 (18:50:32), encja ciśnienia „niedostępna” zamiast ostatniej wartości.
  Po powrocie do 9600 (18:51:00) odczyty wróciły same.
- Bez alarmu i bez restartu. Niesprawdzone: przerwany przewód i zanik zasilania modułu, po docelowym okablowaniu.

### Czujnik ciśnienia — zamknięcie HIL-36 — 2026-12-21
Decyzja właściciela: HIL-36 zamknięty w zakresie opisanym w tabeli. Ciśnienie jest tylko pokazywane i alarmowane, nie steruje
podlewaniem.
- Odczyty z bazy serwera tego dnia (0.6.0-rc.7, bez odczytu manometru): przed pompowaniem 0,01–0,06 bar, najwyżej 5,07 bar o 18:43,
  potem spadek do około 4,2 bar o 18:51. Bez manometru nie wiadomo, czy to nieszczelność układu.
- Dokładność przy ciśnieniu innym niż 1,6 bar pozostaje niesprawdzona. Do porównania przy docelowej instalacji.

### Doba pracy — `0.6.0-rc.7` — 2026-12-22 (obserwacja, HIL-34 punkt 3)
Diagnostyka przekazana przez właściciela przed wgraniem 0.6.0-rc.11, 78 174 s (21 h 43 min) od startu. `build` `elf:17f908554`, `ota_0`,
`pending_verify` false, `reset_reason` `poweron`. Czas pracy odpowiada startowi po powtórce HIL-38 (2026-12-21, ok. 18:25).
- **RS485:** 76 677 z 76 677 zapytań bez błędu, `echo` false, moduł pod adresem 2 `online`, wejście 1: 4,002 mA (manometr nieodczytany).
- **Sieć i MQTT:** tylko Wi-Fi, RSSI -51 dBm, `reconnects` 0; jedno połączenie MQTT, 90 zdarzeń opublikowanych, bez luk i utraconych
  wiadomości.
- **Sprzęt i historia:** wszystkie liczniki błędów 0. `rtc_valid_at_boot` false (brak baterii RTC), czas z SNTP.
- **Pamięć:** `alloc_failures` 0, `rs485_stack_min_free` 2532 B. `internal_free` 151 555 B i `internal_min_free` 69 468 B: o 1,4 i 2,7 KB
  więcej niż w 0.6.0-rc.5 po 14 h 16 min (150 123 i 66 780 B), mimo dłuższej pracy. Nie widać wycieku. `internal_min_free` po 330 s
  wynosiło 79 812 B; to najniższa wartość od startu, więc jej spadek sam nie świadczy o wycieku.
- `last_rejected_version` 0.6.0-rc.7 pochodzi z prób HIL-38 (odrzucona kopia w `ota_1`), nie z działającego obrazu.

### Wyświetlacz OLED, pierwsze uruchomienie — 2026-12-22 (HIL-39, zamknięty 2026-12-23)
Podłączył i uruchomił właściciel („działa”, zdjęcie z 17:35), moduł 1,3 cala w obudowie obok sterownika.
- Na zdjęciu ekran czujnika: „Ciśnienie wody”, 17:35, 0,00 bar, wartości skrajne i początek wykresu. Tekst czytelny, polskie znaki
  poprawne, bez widocznego przesunięcia i zakłóceń.
- Firmware 0.6.0-rc.11 wgrany z panelu o 17:33:40, start 17:33:43, `ota_confirmed` 17:34:43 (historia zdarzeń w bazie serwera).
- **Właściciel zgłosił „ok”** dla: obrazu testowego z ramką i zgodności z podglądem, ekranu podlewania ze STOP i rozbrojeniem,
  wygaszania i budzenia, odłączenia przewodu SDA w trakcie podlewania.
- **Zgodne z historią:** program z panelu 17:37:31–17:37:56 (sekcja 1, 24 s, zatrzymany); sekcja 1 ręcznie od 17:50:37, STOP
  i rozbrojenie o 17:50:45. Od startu o 17:44:15 (`poweron`) do 17:59 bez restartu, alarmu przekaźników i trybu awarii.
- **Historia nie potwierdza dwóch punktów:** 1) krótkie wciśnięcie przycisku (`di8`, 17:50:14) było przy sterowniku już uzbrojonym
  (automat od 17:44:15), więc nie pokazuje, że przy rozbrojonym nie uzbraja; 2) najdłuższe podlewanie trwało 24 s, więc odłączenie
  SDA, powrót obrazu i dalsze podlewanie nie zmieściły się w jednym przebiegu 5 min. Oba powtórzone tego samego dnia:
- **Powtórka, przycisk (punkt 4):** krótkie wciśnięcie o 18:00:10 przy rozbrojonym sterowniku (od 17:50:45). Ekran się zapalił, tryb bez
  zmiany; uzbrojenie dopiero z panelu o 18:01:32. Zgodne z oczekiwaniem.
- **Powtórka, przewód SDA (punkt 5):** sekcja 1 od 18:01:41 do 18:06:41, pełne 300 s, `completed`. Po odłączeniu SDA ekran zatrzymał się na
  ostatnim obrazie, po podłączeniu po chwili wrócił do bieżących treści (czasu nie zmierzono). Bez alarmu, restartu i zmiany trybu.
- **Układ: SH1106** (właściciel). Sekwencja startowa i przesunięcie o 2 kolumny z `oled.cpp` pasują do tego modułu.
- **Punkt odniesienia do doby pracy, 1500 s od startu (ok. 18:09):** `build` `elf:65660a198` zgodny z `dist/0.6.0-rc.11`, `ota_1`,
  `pending_verify` false. `internal_free` 138 759 B, `internal_min_free` 57 416 B, `heap_free` 8 485 047 B, `display_stack_min_free` 3400 B
  z 6144, `rs485_stack_min_free` 2524 B, `alloc_failures` 0. RS485 1471 z 1471 zapytań, MQTT bez strat, liczniki błędów 0.
- `internal_free` o 12,8 KB, a `internal_min_free` o 12,1 KB mniej niż w 0.6.0-rc.7 po 21 h 43 min. Z tego 9,8 KB to stos zadania
  wyświetlacza (6144 B) i jego dane statyczne (3648 B według mapy linkera); reszta, ok. 3 KB, nierozpisana (sterownik I2C, wahania sterty).
- **Doba pracy liczona od nowa:** zasilanie wyłączone o 18:54 (dwa starty `poweron`, 18:54:49 i 18:55:21), liczy się start o 18:55:21.
  Punkt odniesienia pamięci zostaje, wersja jest ta sama.
- **Obraz zgodny z pracą sterownika:** zdjęcie właściciela z 20:22, „Miskanty Prawa”, 00:06, „czeka”, 10/10. W historii program z 10 cyklami od
  20:04:00, przerwa od 20:22:05 i ostatnia sekcja 7 na 6 s od 20:22:10. Program zakończony o 20:22:16 z kodem `completed`.
- **Odczyt pośredni, 56 820 s (15 h 47 min) od startu, 2026-12-23 ok. 10:42** (diagnostyka od właściciela, zdarzenia z bazy serwera).
  Ten sam obraz i ten sam start (18:55:21), bez restartu. Doba kończy się 2026-12-23 o 18:55, więc punkt 7 pozostaje otwarty.
  - Odczyt w trakcie programu 3 z harmonogramu (start 10:00:00). Wcześniej program 5 z 10 cyklami: `completed`. Bez nowych alarmów.
  - RS485 55 728 z 55 728 zapytań. Liczniki błędów przekaźników, sygnalizacji i historii 0, `alloc_failures` 0, Wi-Fi `reconnects` 0, RSSI -53 dBm.
  - `internal_free` 135 199 B i `internal_min_free` 51 644 B: o 3,6 i 5,8 KB mniej niż po 1500 s. `heap_free` 8 481 163 B (o 3,9 KB mniej).
    Dwa odczyty, drugi w trakcie podlewania, nie rozstrzygają o trendzie; do porównania z odczytem po dobie, najlepiej w spoczynku.
  - `display_stack_min_free` 3280 B z 6144 (było 3400), `rs485_stack_min_free` 2524 B bez zmian.
  - `mqtt.connects` 2: jedno ponowne połączenie z brokerem, godzina i przyczyna nieznane. `event_gaps`, `publish_lost` i `outbox_deleted` 0,
    serwer nie zgłosił `device_offline`.
  - `display.errors` nadal nieodczytane: nie ma go w `GET diagnostics`.
  - Ciśnienie w nocy (baza serwera, bez manometru): najwyżej 5,67 bar o 01:57, potem spadek o ok. 0,09 bar/min do 0,57 bar o 02:52 i zero
    od 02:53. Układ pompował i na koniec spuścił właściciel. Sam spadek powtarza się w każdej próbie: 12 wcześniejszych od 2026-12-19
    do 2026-12-22 dało 0,11–0,16 bar/min, więc ostatnia była najwolniejsza. Wskazuje to na nieszczelność układu próbnego; miejsce
    nieustalone, próby szczelności nie było.
- **Doba pracy (punkt 7), 91 647 s (25 h 27 min) od startu, 2026-12-23 ok. 20:22** (diagnostyka od właściciela, zdarzenia z bazy serwera).
  Ten sam obraz `elf:65660a198`, bez restartu od 18:55:21. **Zgodne z oczekiwaniem.**
  - Pamięć wewnętrzna, trzy odczyty tego samego obrazu (pierwszy z wcześniejszego uruchomienia):

    | Od startu | `internal_free` | `internal_min_free` | `display_stack_min_free` |
    |---|---|---|---|
    | 25 min | 138 759 B | 57 416 B | 3400 B |
    | 15 h 47 min (w trakcie podlewania) | 135 199 B | 51 644 B | 3280 B |
    | 25 h 27 min (pół minuty po programie) | 134 651 B | 51 644 B | 3280 B |

    Przez ostatnie 9 h 40 min `internal_free` spadło o 548 B, a najniższy poziom i stos wyświetlacza się nie zmieniły. Nie widać wycieku.
    `alloc_failures` 0, `heap_free` 8 480 759 B.
  - Pięć programów z harmonogramu tego dnia zakończonych kodem `completed`, bez nowych alarmów i luk w historii serwera.
  - RS485 89 877 z 89 877 zapytań. Liczniki błędów przekaźników, sygnalizacji i historii 0, Wi-Fi `reconnects` 0, RSSI -46 dBm.
  - MQTT: `connects` nadal 2, więc od rana bez ponownych połączeń; 114 nowych zdarzeń i tyle samo opublikowanych.
  - Ciśnienie (baza serwera, bez manometru): napompowane o 11:57 do 4,9 bar i stałe do 17:18, o 17:19 spadek do 4,28 bar w ciągu minuty,
    potem stałe do 20:22. Przed pompowaniem właściciel doszczelnił układ, a o 17:19 upuścił trochę powietrza. Wcześniejszy
    powolny ubytek był więc nieszczelnością układu próbnego, nie błędem czujnika ani odczytu.
- Nieopisane: `display.errors` (jest w `GET display`, nie ma go w diagnostyce ani na stronie panelu), obrót, jasność nocna, ekran
  wsiąkania. Niewykonany: punkt 6 (zwarcia).
- **HIL-39 zamknięty jako zaliczony decyzją właściciela, 2026-12-23**, z pominięciem punktu 6. Zachowanie przy zwarciu SDA lub SCL
  w trakcie podlewania nie jest więc sprawdzone na płytce; za brakiem wpływu na przekaźniki przemawia osobna magistrala i próba z odłączonym SDA.

### Prawie 75 h pracy, dwie przerwy i zamknięcie HIL-34 i HIL-37 — `0.6.0-rc.11` — 2026-12-26
Źródło: baza serwera domowego (odczyt), bez diagnostyki sterownika, więc bez pomiaru pamięci i liczników RS485. Obraz na płytce jest
bajtowo identyczny z wydaniem `v0.6.0-rc.11`.
- **Praca ciągła 74 h 50 min:** od 2026-12-22 18:55:21 do 2026-12-25 21:46, bez restartu i bez utraty łączności. 14 programów
  z harmonogramu: 13 `completed`, jeden przerwany po 60 s deszczu (2026-12-25 10:18:36), dwa następne pominięte z powodu deszczu.
  Bez nowych alarmów poza `time_invalid` przy starcie (brak baterii RTC).
- **Dwie przerwy:** 2026-12-25 od 21:46 do 00:58 i 2026-12-26 od 11:36 do 11:54. Po drugiej alarm `reset_abnormal` z kodem `brownout`,
  po pierwszej tylko `time_invalid`. Przyczyna `brownout` (właściciel): na zasilaczu laboratoryjnym było w międzyczasie inne urządzenie,
  a po ponownym podłączeniu sterownika został za niski limit prądu. To nie usterka sterownika ani firmware. Po obu programy szły dalej według harmonogramu,
  a odczyty czujnika wróciły same. Nie wiadomo, czy moduł RS485 też stracił wtedy zasilanie, więc nie liczy się to jako punkt 5 ani 8
  testu HIL-34.
- **STOP w trakcie wyszukiwania (HIL-34, punkt 6), tylko symulator:** wyszukiwanie 1–247, w jego trakcie 5 razy start sekcji i STOP.
  Za każdym razem wyjścia wyłączone, sterownik rozbrojony, `latency_ms` 0, wyszukiwanie trwało dalej. Na płytce nie wykonano.
- **HIL-34 i HIL-37 zamknięte jako zaliczone decyzją właściciela** w zakresie z tabeli (ADR-062). Niewykonane próby z przewodami i zasilaniem
  modułu do zrobienia przy docelowej instalacji.

### Kontrola obrazów wydania `v0.6.0` — 2026-12-27

Obrazy z wydania GitHub `v0.6.0` (pre-release, commit `18c7244`): pliki zgodne z `SHA256SUMS`, atestacja pochodzenia z `release.yml`
poprawna, oba obrazy bajtowo identyczne z lokalnym buildem kontrolnym, `sdkconfig` bez `CONFIG_GC_BENCH_FAULT_INJECT` i bez
`CONFIG_GC_MODBUS_ENABLE`. Względem 0.6.0-rc.11 zmieniły się numer wersji i status sprzętu (ADR-051). Zawory odłączone; czasy i zdarzenia
z bazy serwera, diagnostyka od właściciela.

- Aktualizacja rc.11 → 0.6.0 przez serwer przy połączonym MQTT: STOP i rozbrojenie 01:07:02, `ota_started` 01:07:37 (1 362 400 B),
  `ota_applied` 01:07:49, `boot sw` 01:07:51 (wyjścia wyłączone), `ota_confirmed` 01:08:52, bez `task_wdt`.
- Sterownik `gardencontrol-controller-0.6.0.bin` (SHA-256 `cb95efd5…76e4debb`): `fw_version` 0.6.0, `build` `elf:498143ec7` zgodny
  z hashem ELF obrazu wydania, `ota_0`, `pending_verify` false, `hw_status` `HIL_VALIDATED`, `hil_report` 0.6.0-rc.11.
- Uzbrojenie z panelu, sekcja 1 ręcznie, STOP po 10 s: sekcja wyłączona i sterownik rozbrojony w tej samej sekundzie.
- Program 1 z harmonogramu, 01:11:00–01:16:55: sekcje 1, 8, 2, 4, 6, 3 po 55 s, przerwy 5 s, `completed`. Wszystkie zdarzenia przez MQTT
  z opóźnieniem 0 s.
- Diagnostyka po programie (566 s od startu): `alloc_failures`, `tca9554_errors`, `signal_errors`, `write_errors`, `torn_records`,
  `dropped` 0; MQTT `connects` 1, `outbox_deleted`, `publish_lost`, `publish_failures`, `event_gaps` 0; RS485 557 z 557 zapytań, moduł pod
  adresem 2 online, kanał 1 8,13 mA; Wi-Fi bez ponownych połączeń, RSSI -50 dBm, Ethernet bez kabla.
- Pamięć: `internal_free` 136 959 B, `internal_min_free` 45 836 B, `display_stack_min_free` 3396 B. Najniższy poziom o 5,8 KB niższy niż
  w rc.11 po 25 h 27 min (51 644 B), przy tym samym kodzie i po 9 min pracy; `internal_free` w spoczynku jest podobne. Przyczyna nieustalona
  (wygląda na chwilowy dołek), do obserwacji przy dłuższej pracy (odczyt po 21 h 34 min niżej).
- Właściciel: „wszystko wydaje się ok”; bez osobnego opisu przekaźników, diody i wyświetlacza.
- Commissioning `gardencontrol-commissioning-0.6.0.bin` (SHA-256 `5a651dc6…c9563ab7`): nie uruchomiony na płytce.
- Raport bramki: `docs/hil-reports/0.6.0.json`; `check_hil_report.py` na pobranych plikach wydania: zaliczony.
- **Odczyt po 77 638 s (21 h 34 min) od startu, 2026-12-27 ok. 22:42** (diagnostyka od właściciela, zdarzenia z bazy serwera). Ten sam
  obraz `elf:498143ec7`, bez restartu od 01:07:51.
  - Pamięć wewnętrzna, ten sam start:

    | Od startu | `internal_free` | `internal_min_free` | `display_stack_min_free` |
    |---|---|---|---|
    | 9 min | 136 959 B | 45 836 B | 3396 B |
    | 21 h 34 min (w spoczynku) | 134 655 B | 45 836 B | 3268 B |

    Najniższy poziom nie zmienił się od 9. minuty, więc był to jednorazowy dołek z pierwszych minut; przyczyna nadal nieustalona.
    `internal_free` jest takie jak w rc.11 po 25 h 27 min (134 651 B). Nie widać wycieku. `alloc_failures` 0,
    `heap_free` 8 480 459 B, `rs485_stack_min_free` 2528 B.
  - Pięć programów z harmonogramu (01:11, 10:00, 12:00, 18:30, 20:04): wszystkie `completed`, 55 przebiegów sekcji, 7165 s z 7165 s planu.
    Bez alarmów. Jedyna luka w numeracji historii to przeskok o 128 przy starcie.
  - RS485 76 125 z 76 125 zapytań. MQTT `connects` 1, bez strat. Wi-Fi `reconnects` 0, RSSI -50 dBm, Ethernet bez kabla.
    Liczniki błędów przekaźników, sygnalizacji i historii 0.

### Przepływomierz YF-B10, próba na sucho — `0.7.0-rc.1` — 2026-12-31 (HIL-40, w toku)
Czujnik nie był w rurze, turbinkę obracało dmuchanie. Wyniki podał właściciel w rozmowie, bez zapisu wartości Hz i l/min.
- **Podłączenie:** zasilanie z pinu 5 V płytki, czarny do minusa zasilacza płytki, żółty do DI. Bez połączenia z DGND dioda wejścia nie
  reagowała. Między minusem a DGND było 4,8 V, skaczące podczas dmuchania; po odłączeniu żółtego 0 V. Po połączeniu minusa z DGND dioda
  zaczęła mrugać. Ta część na obrazie sprzed aktualizacji.
- **Punkt 3, panel:** po wgraniu 0.7.0-rc.1 i włączeniu przepływomierza wszystko w porządku.
- **Punkt 4, podlewanie:** działało normalnie.
- **Punkt 6, restart:** suma litrów zachowana.
- **Niezgłoszone, do zrobienia:** napięcie DI–DGND bez czujnika (1), polecenia commissioning (2), odłączenie żółtego przewodu (5), powrót
  wejścia do zwykłej funkcji (7).
- **Poza tą próbą:** dokładność i kalibracja z wodą, częstotliwości bliskie 400 Hz, osobny zasilacz 5 V, układ 12–24 V.
