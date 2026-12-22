# Raport audytu GardenControl v0.1.0 (wydanie poprawkowe 0.2.0)

> Wersja końcowa (2026-12-11). Końcowa regresja na ostatnim commicie (rozdz. 5.1) i kontrolna przebudowa z porównaniem bajtowym artefaktów `dist/0.2.0` (rozdz. 6) zakończone.

Data: 2026-12-10. Audytowane wydanie: **0.1.0** (commit `1898def`, build `ecb88fc`). Wydanie po poprawkach: **0.2.0**, kod końcowy `f32efde`.

> **Status: UNVERIFIED_HARDWARE / READY_FOR_BENCH_TESTS — to NIE jest wydanie produkcyjne.**
> Firmware nigdy nie działał na płytce Waveshare ESP32-S3-ETH-8DI-8RO. Wszystkie wyniki poniżej pochodzą z testów hosta, sanitizerów, symulatora i kompilacji ESP-IDF. Gotowość produkcyjną można rozważać dopiero po przejściu checklisty HIL (docs/HARDWARE_VALIDATION.md), testach awarii na fizycznym urządzeniu i próbie hydraulicznej pod nadzorem. Nie podłączać elektrozaworów przed przejściem bramki sprzętowej.

## 1. Zakres i metoda

Audyt wykonało sześciu niezależnych subagentów, każdy w izolowanym worktree Git, bez zmian w głównym repozytorium (sondy i testy próbne pozostały poza repozytorium). Każde ustalenie zawiera miejsce w kodzie, scenariusz awarii i sposób weryfikacji (sonda/test, odczyt kodu lub źródło dokumentacji).

| Audytor | Obszary ze zlecenia |
|---|---|
| A1 — architektura i licencje | architektura i jakość kodu; zgodność licencyjna zależności |
| A2 — bezpieczeństwo nawadniania | bezpieczeństwo nawadniania; zachowanie podczas restartów; odporność na utratę zasilania |
| A3 — współbieżność i pamięć | zarządzanie pamięcią ESP32; wyścigi wątków i zakleszczenia (TSan 5×83, ASan 2×, test obciążeniowy STOP) |
| A4 — API/WWW/MQTT | bezpieczeństwo REST API, WWW i MQTT; wydajność interfejsu WWW (symulator, Playwright, sondy HTTP/MQTT) |
| A5 — harmonogramy | poprawność harmonogramów, DST, skoki czasu (sondy losowe i wyczerpujące względem glibc) |
| A6 — sprzęt i RS485 | zgodność z dokumentacją Waveshare (wiki, kod demo, karty katalogowe TI/NXP/Espressif); awarie komunikacji RS485 (symulowany transceiver z echem, śmieciami i opóźnieniami) |

Następnie w głównym repozytorium: poprawki z testami regresji, nieblokujący Modbus (rozdz. 4), rozszerzona regresja i symulacje awarii (rozdz. 5), czysty build i weryfikacja artefaktów (rozdz. 6).

## 2. Podsumowanie

| Priorytet | Ustaleń | Naprawione | Częściowo | Otwarte / dokumentacja / bez zmian |
|---|---|---|---|---|
| Wysoki | 11 | 9 | 1 | 1 |
| Średni | 28 | 23 | 4 | 1 |
| Niski | 39 | 21 | 5 | 13 |
| Info | 18 | 3 | 1 | 14 |
| **Razem** | **96** | **56** | **11** | **29** |

Liczby obejmują 95 ustaleń audytorów i 1 ustalenie z symulacji awarii (FSIM-1); ustalenia zduplikowane między obszarami (np. ARCH-1 = DEAD-1 = API-2) liczone są osobno, tak jak w raportach źródłowych.

Najważniejsze naprawione defekty:
- **SAFE-1:** każdy cykl z zaworem głównym po pierwszym mógł przejść w FAULT.
- **SAFE-2:** wejście STOP aktywne od chwili, gdy staje się ważne, było ignorowane.
- **ARCH-2/SAFE-3:** STOP nie anulował poleceń startu czekających w kolejce.
- **MEM-1/API-1:** zagnieżdżony JSON przepełniał stos — awaria urządzenia bez uwierzytelnienia.
- **ARCH-1/DEAD-1/API-2:** jeden wolny klient HTTP blokował cały serwer.
- **MEM-2:** szczyty sterty mogły przekroczyć dostępną pamięć.
- **RS485-1:** echo transceivera mogło udawać odpowiedź modułu.
- **HW-2:** rok z RTC ustawiony fabrycznym firmware był przesunięty o 30 lat.
- **MQTT-1:** STOP przez MQTT mógł zostać odrzucony jako duplikat.

## 3. Ustalenia, priorytety i poprawki

Priorytety: **Wysoki** — możliwe niebezpieczne zachowanie wyjść, awaria urządzenia lub utrata kontroli bez warunków szczególnych; **Średni** — błąd z realnym skutkiem w określonych warunkach; **Niski** — wąski scenariusz, diagnostyka, wygoda; **Info** — obserwacja bez defektu. Status: **naprawione** (poprawka + test regresji tam, gdzie da się to sprawdzić na hoście), **częściowo**, **otwarte** (ryzyko pozostałe, rozdz. 7), **dokumentacja**. Identyfikatory zachowano z raportów audytorów; duplikaty między obszarami są oznaczone „=”.

### 3.1 Architektura, jakość kodu, licencje

| ID | Priorytet | Problem | Status | Poprawka |
|---|---|---|---|---|
| ARCH-1 (= DEAD-1 = API-2) | Wysoki | Pętla odbioru treści HTTP na urządzeniu bez limitu: jeden klient wstrzymujący wysyłanie blokował jedyne zadanie serwera HTTP | naprawione | 741d735 (koniec po 2 timeoutach odbioru, limit treści sprawdzany przed odczytem), f32efde (całkowity limit czasu treści) |
| ARCH-2 (= SAFE-3) | Wysoki (mało prawdopodobny) | STOP nie usuwał poleceń już czekających w kolejce — start mógł wykonać się tuż po STOP | naprawione | f2cba32 (`cancelled_by_stop`), test SAFE-3 |
| ARCH-3 | Średni | OFF uznawany za potwierdzony samym ACK sterownika | naprawione | f2cba32 (odczyt zwrotny po OFF, inaczej UNKNOWN), test ARCH-3 |
| ARCH-4 (= RST-1) | Średni | Nowszy, niepoprawny zapis konfiguracji przesłaniał późniejsze zapisy — konfiguracja traciła się po każdym restarcie | naprawione | f2cba32 (`load_boot_config`, rewizja kontynuowana od najwyższej zapisanej), test RST-1 |
| ARCH-5 | Średni | `PUT config` poza limitem częstotliwości | naprawione | 741d735 |
| ARCH-6 | Średni | Zduplikowany kod startowy urządzenia i symulatora | częściowo | f2cba32 (wspólne `config_boot`); reszta kleju platformy nadal osobno |
| ARCH-7 | Średni | docs/API.md niezgodne z kodem (fazy, `confirmation`, odpowiedź `GET config`, `stats`, kody błędów) | naprawione | c9053cc |
| ARCH-8 | Niski | Symulowany restart nie odtwarza wszystkich obiektów jak prawdziwy restart | otwarte | dotyczy tylko symulatora; F5 w symulacjach awarii potwierdza rozbrojenie i wyłączone wyjścia |
| ARCH-9 (⊂ DEAD-2) | Niski | Most MQTT trzymał blokadę podczas oczekiwania na silnik | naprawione | ea87606 |
| ARCH-10 (= MQTT-3) | Niski | Luźne parsowanie liczbowych payloadów MQTT (`strtol` bez zakresu) | naprawione | 741d735 |
| ARCH-11 | Niski | Zaległe usunięcia encji discovery giną przy ponownym połączeniu; wyłączenie discovery nic nie czyści | otwarte | encje-sieroty w HA; usuwane ręcznie |
| ARCH-12 | Niski | Komentarz AlarmTable obiecywał, że alarmy krytyczne nigdy nie są usuwane | naprawione (komentarz) | 493ea46; zachowanie bez zmian, każdy alarm jest też w historii |
| ARCH-13 (= SCHED-1) | Niski | Walidacja limitu cyklu ignorowała `adjust_pct` i zawór główny | naprawione | 71c26e5 |
| ARCH-14 | Niski | Luki w testach (STOP z kolejką, ARCH-3, ARCH-4, limit PUT, przepełnienie alarmów) | częściowo | `tests/test_audit_regressions.cpp` pokrywa ARCH-2/3/4; brak testu przepełnienia AlarmTable |
| ARCH-15 | Info | Martwy kod i drobne nieścisłości (`Err::ConfigInvalidState`/`Internal`, `GC_GIT_REV`, odwołanie do ADR) | częściowo | 493ea46 (ADR), c9053cc (kody udokumentowane jako nieużywane) |
| LIC-1 | Średni | Brak pliku LICENSE projektu i nagłówków SPDX | otwarte — decyzja właściciela | rozdz. 8 |
| LIC-2 | Średni | Paczka `dist/` bez informacji o licencjach komponentów zewnętrznych | naprawione | c9053cc (`THIRD_PARTY_NOTICES.md` z tekstami licencji z przypiętego toolchaina) |
| LIC-3 | Info | Mbed TLS ma podwójną licencję | dokumentacja | c9053cc (wybór Apache-2.0 zapisany w notices) |
| LIC-4 | Info | Brak informacji o pochodzeniu `third_party/cjson` | naprawione | c9053cc (README z commitem źródłowym i SHA-256; kopia identyczna bajtowo z IDF) |
| LIC-5 | Info | Narzędzia deweloperskie/testowe — wyłącznie licencje permisywne, nie są dystrybuowane | bez zmian | — |

### 3.2 Bezpieczeństwo nawadniania, restarty, zasilanie

| ID | Priorytet | Problem | Status | Poprawka |
|---|---|---|---|---|
| SAFE-1 | Wysoki | Każdy cykl zaworu głównego po pierwszym mógł sam przejść w FAULT (licznik bezczynności nie był zerowany po zamknięciu) | naprawione | f2cba32, test SAFE-1 |
| SAFE-2 | Wysoki | Wejście STOP aktywne w chwili, gdy staje się ważne, nie zatrzymywało pracy; rekonfiguracja gubiła stan wejścia | naprawione | f2cba32, 2 testy SAFE-2 |
| SAFE-3 | Średni | = ARCH-2 | naprawione | f2cba32 |
| SAFE-4 | Średni | HIL-04/05 w trybie `restart` dałyby fałszywe PASS (handler zamykający przekaźniki działa tylko przy `esp_restart`) | naprawione | ea87606 (`reset_test … restart_raw`), c9053cc (procedura HIL) |
| SAFE-5 | Niski | Home Assistant pokazywał sekcję z wyjściem UNKNOWN jako OFF | naprawione | 59b39ab (`output_state`, szablon zwraca `unknown`) |
| SAFE-6 (= SCHED-7) | Niski | Nieczytelny czujnik deszczu/STOP nie blokował startów automatycznych | naprawione | f2cba32 (`rain_unknown`, STOP nieczytelny = aktywny), test SAFE-6 |
| RST-1 | Średni | = ARCH-4 | naprawione | f2cba32 |
| RST-2 | Niski | Obraz OTA potwierdzany bez sprawdzenia zdrowia | naprawione | 643d468 (ekspander OK, pętla silnika żyje, tryb ≠ FAULT) — niezweryfikowane na urządzeniu |
| RST-3 | Info | Przy panic/WDT przekaźnik pozostaje ON także na czas zapisu core dump do flash | dokumentacja | c9053cc (pomiar w HIL-05) |
| RST-4 (= SCHED-2) | Niski | Po restarcie pierścień deduplikacji harmonogramu nadpisywał najnowszy wpis — start mógł się powtórzyć | naprawione | 71c26e5, test SCHED-2 |
| PWR-1 | Niski | Konfiguracja stosowana w RAM przed zapisem; timeout mógł zastosować ją później bez zapisu | częściowo | ea87606 (polecenie po timeoucie nie wykona się — RACE-1); kolejność „zastosuj, potem zapisz” bez zmian |
| PWR-2 | Info | Zapis RTC niechroniony przed zanikiem zasilania | naprawione | ea87606 (zapis przy zatrzymanym zegarze + znacznik ważności) |
| PWR-3 | Info | Symulator nie synchronizuje katalogu po `rename` | otwarte | bez skutku dzięki zapisowi A/B |

### 3.3 Pamięć ESP32, wyścigi i zakleszczenia

| ID | Priorytet | Problem | Status | Poprawka |
|---|---|---|---|---|
| MEM-1 (= API-1) | Wysoki | Głęboko zagnieżdżony JSON przepełniał stos zadania — awaria bez uwierzytelnienia | naprawione | 741d735 (prescan: głębokość ≤ 16, NUL), 643d468 (watchpoint końca stosu), test API-1 |
| MEM-2 (= PERF-4) | Wysoki | Szczyty sterty przy dużych żądaniach (płaska tablica 24 KB ≈ 400 KB węzłów cJSON); każda nieudana alokacja = abort | częściowo | 643d468 (maks. 4096 wartości JSON, zwalnianie drzewa przed zapisem, metadane slotów w RAM, historia ≤ 100, licznik `alloc_failures`); szczyt dla maksymalnej konfiguracji do zmierzenia w HIL |
| MEM-3 | Średni | Stos zadania main 3584 B dla całego startu | naprawione | 643d468 (8192 B) |
| MEM-4 | Średni | Ignorowany wynik `esp_mqtt_client_enqueue` | naprawione | 643d468 (ponowienie przy pełnym outboxie, liczniki) |
| MEM-5 | Niski | `std::mutex` w ESP-IDF nie zwalnia zasobu FreeRTOS (≈100 B na odtworzenie mostu MQTT) | otwarte | wyciek tylko przy zmianie konfiguracji/hasła MQTT |
| MEM-6 | Niski | Utrata zdarzeń historii przy długich przestojach zapisu; chwilowe luki na granicy RAM/flash | otwarte | licznik `dropped` w diagnostyce |
| MEM-7 | Niski | Kontenery mostu MQTT rosną przy zmianach ID; discovery budowane w całości (~66 KB) | otwarte | ograniczone przestrzenią ID |
| DEAD-1 | Wysoki | = ARCH-1 | naprawione | 741d735, f32efde |
| DEAD-2 | Średni | Blokady trzymane podczas blokujących wywołań sieciowych | naprawione | ea87606 (most MQTT zwalnia blokadę na czas oczekiwania na silnik; publikacja przez kolejkę — ADR-018) |
| DEAD-3 | Niski (HIL) | Zadanie silnika (prio 10) mogło być zagłodzone przez odbiór W5500 (15) | naprawione — do pomiaru | 643d468 (prio 16), pomiar HIL-12/16 |
| DEAD-4 | Niski (symulator) | `POST sim/reboot` głodzony przez pętlę silnika (potwierdzone w symulacji awarii F5: 10,6 s) | naprawione | 87ffc1a (restart wykonywany przez wątek silnika; 0,01 s) |
| RACE-1 | Średni | Polecenie, na które wywołujący przestał czekać, wykonywało się później | naprawione | ea87606, test RACE-1 |
| RACE-2 | Średni (symulator) / Niski | Wygaszenie wszystkich sesji i limitera przy nieuporządkowanych znacznikach czasu | naprawione | ea87606, test RACE-2 |
| RACE-3 | Niski | W ESP-IDF `condition_variable::wait_for` liczy timeout zegarem ściennym — skok SNTP wstecz w mikrosekundowym oknie może wydłużyć oczekiwanie silnika i wywołać TWDT | otwarte | rozdz. 7 |
| RACE-4 | Info | Globalny stan błędu cJSON | bez zmian | nieużywany przez kod |

### 3.4 Bezpieczeństwo REST API, WWW i MQTT; wydajność WWW

| ID | Priorytet | Problem | Status | Poprawka |
|---|---|---|---|---|
| API-1 | Wysoki | = MEM-1 | naprawione | 741d735 |
| API-2 | Wysoki | = ARCH-1 | naprawione | 741d735, f32efde |
| API-3 | Średni | Dowolna strona WWW lub host w LAN mógł zablokować logowanie administratora (backoff globalny) | częściowo | 741d735 (`Content-Type: application/json` wymagany → brak „prostych” żądań cross-site, kontrola `Host`/`Origin`, test API-3); host w LAN nadal może wywołać backoff |
| API-5 | Niski | Symulator: slowloris | otwarte | symulator nasłuchuje tylko na 127.0.0.1 |
| API-7 | Niski | Znak NUL obcinał łańcuchy (logowanie z „hasło\u0000śmieci”) | naprawione | 741d735 |
| API-8 | Info | Odpytywanie odświeża sesję (limit 12 h działa), `GET info` bez logowania, token po HTTP w LAN | bez zmian | ryzyko zaakceptowane w ADR-007 |
| MQTT-1 | Średni | STOP mógł zostać pominięty jako „duplikat” | naprawione | 741d735 (polecenia zatrzymujące nigdy nie są deduplikowane, klucz z typem i obiektem), test MQTT-1 |
| MQTT-2 | Średni | Brak limitu poleceń MQTT; każde odrzucenie trafiało do dziennika (1000 poleceń → 544 utracone zdarzenia) | naprawione | ea87606 (5/s, pula 10, STOP bez limitu, licznik `rejected_rate`) |
| MQTT-3 | Niski | = ARCH-10 | naprawione | 741d735 |
| MQTT-4 | Info | Autentyczność poleceń zależy od ACL brokera; hasło MQTT w NVS bez szyfrowania flash | dokumentacja | docs/MQTT.md (wymagane ACL) |
| MQTT-5 | Niski | Reguła „tylko broker loopback” w symulatorze do obejścia nazwą `127.example` | naprawione | c1e9e61 (sprawdzany rozwiązany adres) |
| PERF-1 | Średni | Wyciek timerów odliczania na pulpicie | naprawione | 59b39ab (zweryfikowane w Playwright: 1 timer po 6 przełączeniach kart) |
| PERF-2 | Średni | Tabela historii przebudowywana w całości, nowy formatter na każdy wiersz | naprawione | 59b39ab (cache formattera, dopisywanie przyrostowe, maks. 1000 wierszy) |
| PERF-3 | Średni | Odpytywanie co 1 s bez kontroli żądań w locie; przyciski przebudowywane co sekundę (utracone stuknięcia) | naprawione | 59b39ab (łańcuch `setTimeout`, maks. 1 żądanie, 1 s / 3 s; przycisk STOP stabilny między odświeżeniami) |
| PERF-4 | Średni (szacunek) | = MEM-2 | częściowo | 643d468 |
| PERF-5 | Niski | Konfiguracja o udokumentowanych maksymalnych rozmiarach (32 sekcje, 16 programów × 32 kroki ≈ 27,4 KB) nie mieści się w limicie 24 KB | otwarte | świadomie: limit pamięci (MEM-2) |
| PERF-6 | Niski | Pliki statyczne pobierane przy każdym wejściu (brak ETag) | otwarte | ≈ 20 KB gzip na wejście |
| PERF-7 | Info | PBKDF2 liczy dwa razy więcej skrótów niż potrzeba (logowanie ≈ 0,3–0,6 s) | naprawione w 0.6.0-rc.8 (host) | bez wpływu na bezpieczeństwo; na płytce z 0.6.0-rc.7 właściciel odczuł 2–3 s, czas po poprawce niezmierzony |
| WEB-1 | Niski | Import niepełnej konfiguracji psuł edytor | naprawione | 59b39ab (kontrola struktury) |
| WEB-2 | Niski | Stronicowanie historii wstecz ukrywało najnowsze zdarzenia | naprawione | 59b39ab |

### 3.5 Harmonogramy

| ID | Priorytet | Problem | Status | Poprawka |
|---|---|---|---|---|
| SCHED-1 | Średni | Walidacja akceptowała programy, które silnik zawsze odrzuca (`cycle_limit`) | naprawione | 71c26e5 (`program_run_seconds`), test SCHED-1 |
| SCHED-2 | Niski | = RST-4 | naprawione | 71c26e5 |
| SCHED-3 | Niski | Pominięty start w luce DST przed lokalną północą (America/Nuuk) nie jest logowany | otwarte | nie dotyczy Europe/Warsaw |
| SCHED-4 | Niski | Starty utracone przez skok zegara do przodu (> 120 s) nie są logowane per program (tylko `time_jump_forward`) | otwarte | rozdz. 7 |
| SCHED-5 | Niski | `adjust_pct` po cichu pomijał lub skracał kroki | naprawione | 71c26e5 (`step_skipped_adjust`, `step_clamped_max`), test SCHED-5 |
| SCHED-6 | Niski (utajony) | Błędny offset DST dla reguł z przejściami blisko Nowego Roku | naprawione | cf061bd; sonda: 4,84 mln chwil bez rozbieżności (przed poprawką 3439) |
| SCHED-7 | Info | = SAFE-6 | naprawione | f2cba32 |
| SCHED-8 | Info | Zakolejkowany program może wystartować z opóźnieniem ograniczonym tylko limitem cyklu | bez zmian | logowane jako `zone_queued` |
| SCHED-9 | Info | `sched_fired` zapisywany ≈ 100 ms po starcie — restart w tym oknie gubi znacznik | otwarte | rozdz. 7 |

Zweryfikowane poprawne (sondy audytora, poza repozytorium): 1,08 mln losowych chwil i 91,2 mln sprawdzeń sekunda po sekundzie dla Europe/Warsaw — 0 rozbieżności z glibc; 21,1 mln minut `local_to_utc` — 0 rozbieżności.

### 3.6 Sprzęt Waveshare i RS485

| ID | Priorytet | Problem | Status | Poprawka |
|---|---|---|---|---|
| HW-1 | Wysoki (znany) | Przekaźniki mogą być ON między resetem MCU a `board_early_init()` (TCA9554 nie resetuje się z MCU, po POR piny są wejściami z podciąganiem) | otwarte — sprzętowe | HIL-03/04/05; niezależne odcięcie zasilania zaworów |
| HW-2 | Średni | Rok zapisany w RTC przez firmware producenta (baza 1970) przyjmowany jako ważny, przesunięty o 30 lat | naprawione | ea87606 (znacznik GardenControl w RAM_byte) |
| HW-3 | Średni/Niski | Control_1 PCF85063 (CAP_SEL, 12/24, STOP) nieczytany i nieustawiany; BCD niesprawdzane | naprawione | ea87606 |
| HW-4 | Niski | `VERIFY_PIN_LEVELS` może dawać fałszywe niezgodności (VOH vs VIH TCA9554 pod obciążeniem) | otwarte — HIL | domyślnie wyłączone; HIL-08 |
| HW-5 | Niski | Odzyskiwanie magistrali I2C tylko po timeoucie; pojedynczy błąd przy OFF | częściowo | c1e9e61 (OFF i `all_off` ponawiane raz) |
| HW-6 | Niski | Reset ekspandera (POR) obsługiwany po cichu | naprawione | c1e9e61 (alarm `output_driver_reset`), test HW-6 |
| HW-7, HW-8, HW-9 | Info | Flash/konsola, piny strapping, W5500 — zgodne ze źródłami | bez zmian | — |
| RS485-1 | Wysoki (utajony) | Echo transceivera własnej ramki FC05 przyjmowane jako odpowiedź modułu | naprawione — do HIL | ea87606 (`CONFIG_GC_RS485_ECHO`, wycinanie echa); obecność echa do sprawdzenia w HIL-13 |
| RS485-2 | Średni | Sterownik asynchroniczny zgłaszał sukces przed potwierdzeniem na magistrali | naprawione | f2cba32 (`pending()`, starty czekają na potwierdzenie), test RS485-2 |
| RS485-3 | Średni | Nic nie odcina wody przy awarii magistrali lub modułu (moduł nie ma watchdoga) | naprawione (wymóg) | ea87606 (walidacja `remote_requires_local_master`), test RS485-3, F0 w symulacji |
| RS485-4 | Średni | Detekcja końca ramki i timeouty UART nie działały zgodnie z założeniem | częściowo | ea87606 (próg bezczynności RX 4 znaki); timeout pierwszego bajtu względem prędkości do sprawdzenia w HIL-13 |
| RS485-5 | Niski/Średni | Śmieci na początku ramki: moduł wykonuje polecenie, a master zgłasza błąd | częściowo | stan zawsze ustalany późniejszym odczytem FC01; brak resynchronizacji ramki |
| RS485-6 | Niski | Spóźniona odpowiedź przyjmowana jako odpowiedź na następne zapytanie | częściowo | ea87606 (okno ciszy + opróżnienie bufora po timeoucie) |
| RS485-7 | Niski | Brak sprawdzenia adresu (0x4000) i tożsamości modułu przed zapisami | otwarte — warunek odblokowania | HIL-13, ADR-023 |
| RS485-8 | Niski | Harmonogram workera: przestarzała migawka poleceń ON, odpytywanie modułu offline bez backoffu | naprawione | ea87606 (przerywanie zapisów ON przy nowym poleceniu, odpytywanie offline co 2 s) |
| RS485-9 | Info | Synchronicznego `ModbusRelayDriver` nie wolno rejestrować na urządzeniu | dokumentacja | ADR-022/023 |

### 3.7 Ustalenia z symulacji awarii (ta sesja)

| ID | Priorytet | Problem | Status | Poprawka |
|---|---|---|---|---|
| FSIM-1 | Niski | Start sekcji na module RS485, który od kilku sekund zwracał błędy CRC, był przyjmowany: zawór główny otwierał się na czas wyprzedzenia, po czym system przechodził w FAULT | naprawione | 87ffc1a (`output_unavailable` przy starcie ręcznym, `skipped_output_unavailable` przed otwarciem zaworu głównego), test FSIM-1, F2 w symulacji |
| FSIM-2 | Niski (symulator) | = DEAD-4 (restart symulatora 10,6 s) | naprawione | 87ffc1a |

## 4. Nieblokujący Modbus w osobnym zadaniu FreeRTOS (wyjścia zewnętrzne zablokowane)

Zrealizowano zgodnie ze zleceniem (commit 5f3ea4a, poprawki RS485 w f2cba32 i ea87606, ADR-023):

- **Rdzeń (`gc_core`):** `AsyncModbusRelayDriver` implementuje `IOutputDriver`, ale tylko zapamiętuje polecenia; magistralą zarządza wyłącznie `ModbusWorker` (`run_once`/`wait`/`wake`/`stop`). Silnik nigdy nie czeka na RS485: STOP przy odłączonym module trwa 0–1 ms (w v0.1.0 400–540 ms).
- **Kolejność i potwierdzenia:** OFF zawsze przed ON. Zapis ON jest przerywany, gdy nadejdzie nowsze polecenie. Stan uznawany jest dopiero po odczycie FC01: `pending()` blokuje kolejny start do potwierdzenia (break-before-make między wyjściami lokalnymi i zdalnymi). Przekaźnik włączony bez polecenia jest natychmiast wyłączany. Moduł offline jest odpytywany co 2 s. Brak aktualnego odczytu ⇒ UNKNOWN, nigdy OFF.
- **Urządzenie (`gc_platform/modbus_rtu.cpp`):** zadanie `gc_modbus` (priorytet 4, stos 4 KB, poza TWDT) i transport UART1 RS485 (TX GPIO17, RX GPIO18, auto-kierunek). Próg bezczynności RX wynosi 4 znaki. Echo własnej ramki jest opcjonalnie wycinane (`CONFIG_GC_RS485_ECHO`). Po timeoucie następuje okno ciszy. Diagnostyka trafia do `GET diagnostics` → `modbus`.
- **Blokada:** `kOutputsLocked = true` — worker tylko czyta stan (FC01, wersja 0x8000) i nigdy nie zapisuje. Moduł nie jest rejestrowany w `SafeOutputs`, więc sekcja na `mb*` nie przejdzie walidacji na urządzeniu. Cały monitor jest domyślnie wyłączony (`CONFIG_GC_MODBUS_ENABLE=n`).
- **Warunki odblokowania (ADR-023):** HIL-13, czyli echo, odczyt adresu 0x4000 przed zapisem, timeouty względem prędkości, odpięcie A/B, restart MCU i zanik zasilania modułu. Dodatkowo lokalny zawór główny NC (wymuszany walidacją `remote_requires_local_master`) oraz nowy ADR.
- **Testy:** `test_modbus_async.cpp` (7 testów, także pod TSan), testy RS485-2/RS485-3 w `test_audit_regressions.cpp`, symulacje F0–F3 (rozdz. 5).

## 5. Rozszerzone testy regresji i symulacje awarii

### 5.1 Testy hosta (`scripts/test.sh`)

| Przebieg | Commit | Wynik |
|---|---|---|
| `gc_tests` Debug | `c9053cc` | 111 przypadków, 0 błędów |
| `gc_tests` ASan + UBSan | `c9053cc` | 111 przypadków, 0 błędów, brak raportów sanitizera |
| `gc_tests` TSan | `c9053cc` | 111 przypadków, 0 błędów, brak raportów TSan |
| `node --check` web/app.js, web/i18n.js | `c9053cc` | OK |
| `tests/integration/test_mqtt_sim.py` (amqtt 0.12.2, 127.0.0.1) | `c9053cc` | PASS |
| `gc_tests` Debug po dodaniu testu FSIM-1 | `87ffc1a`, `493ea46` | 112 przypadków, 0 błędów |
| **Końcowy przebieg `scripts/test.sh`** (gc_tests Debug, ASan+UBSan, TSan; `node --check`; symulacje awarii; E2E MQTT) | `0a7705a` (2026-12-11) | 112/112 w każdym wariancie, brak raportów sanitizerów; symulacje awarii 22/22 PASS; E2E MQTT PASS; `ALL HOST TESTS PASSED` |

Commit `f32efde` zmienia wyłącznie kod urządzenia (`gc_platform/net.cpp`), który nie jest kompilowany na hoście.

Liczba testów wzrosła z 83 (v0.1.0) do 112. Doszło 7 testów `test_modbus_async.cpp` oraz testy ustaleń audytu w `tests/test_audit_regressions.cpp` i `tests/test_api.cpp`: SAFE-1, SAFE-2 ×2, SAFE-3, SAFE-6, ARCH-3, RS485-2, RS485-3, RST-1, API-1/API-7, API-3 ×2, MQTT-1, SCHED-1, SCHED-2, SCHED-5, SCHED-6, RACE-1, RACE-2, MEM-2, HW-6 i FSIM-1. Każdy test regresji odtwarzał defekt przed poprawką.

Dodatkowo:
- `test_modbus_async` pod TSan: 3 przebiegi bez ostrzeżeń.
- Sondy audytorów (poza repozytorium): TSan 5×83, ASan 2×, test obciążeniowy STOP (≈ 973 STOP na przebieg, 0 timeoutów, maks. 5–15 ms).
- Sondy TZ i harmonogramu — rozdz. 3.5.

### 5.2 Symulacje awarii (`tests/integration/test_fault_sim.py`, symulator `--outputs 16 --modbus`, commit `87ffc1a`)

Wynik: **ALL PASS** — 22 asercje.

| Scenariusz | Obserwacja |
|---|---|
| F0: sekcja zdalna bez lokalnego zaworu głównego | `422 remote_requires_local_master`; z zaworem na `local:8` konfiguracja przyjęta |
| F1: moduł RS485 przestaje odpowiadać w trakcie podlewania | STOP 0 ms, zawór główny `local:8` wyłączony natychmiast; po 4 s `mb1:1 = unknown`, tryb `fault`, alarmy `supervisor_readback_mismatch`, `output_unknown`; 5× STOP: 0–1 ms; uzbrojenie odrzucone (409); po przywróceniu magistrali przekaźnik wyłączony i potwierdzony (`coils=[0]`) |
| F2: błędy CRC na magistrali w spoczynku | start sekcji zdalnej → `409 output_unavailable`, zawór główny nie otwiera się, brak FAULT; sekcja lokalna nadal startuje. Przed poprawką FSIM-1: zawór główny otwarty na 1 s, potem FAULT |
| F3: moduł potwierdza zapis, przekaźnik się nie przełącza | `supervisor_readback_mismatch` → `fault`; zawór główny zamknięty |
| F4: awaria odczytu lokalnych wyjść (I2C) w trakcie podlewania | `readback_failed` → po ≈ 3 s `readback_failed_while_on` → `fault`, wyjścia OFF |
| F5: restart symulatora w trakcie podlewania | odpowiedź 0,01 s (przed poprawką DEAD-4: 10,6 s); po restarcie `disarmed`, wszystkie wyjścia OFF |

### 5.3 Panel WWW (Playwright, symulator, commit `59b39ab`)

- Po 6 przełączeniach kart aktywny jest dokładnie 1 timer (wcześniej każdy powrót na pulpit dodawał timer).
- Maksymalnie 1 żądanie w locie.
- Odpytywanie: 5 żądań `status` w 5 s przy podlewaniu, 2 w 6 s w spoczynku.
- Odliczanie płynne (1:57 → 1:52).
- Przycisk STOP to ten sam element DOM między odświeżeniami i zatrzymuje sekcję.
- Historia dopisuje nowe zdarzenia na górze bez przebudowy tabeli.
- Brak błędów w konsoli poza celowo wywołanym 404.

API symulatora (curl):
- `Origin: http://evil.example` → `403 forbidden_origin`;
- `Content-Type: text/plain` → `415 unsupported_media_type`.

## 6. Build firmware i zgodność artefaktów z końcowym commitem

`scripts/build.sh --clean` na commicie `f32efde` (drzewo czyste) — ESP-IDF v5.5.6 (`880a203a…`), xtensa-esp-elf esp-14.2.0_20260121, `CONFIG_APP_REPRODUCIBLE_BUILD=y`:

| Obraz | Rozmiar aplikacji | Wolne w partycji 3 MB | SHA-256 aplikacji |
|---|---|---|---|
| sterownik `gardencontrol-controller-0.2.0.bin` | 0xc28f0 (796 912 B) | 75% | `b8df57426489fb759e0138865b44ceedf51a1007ae1f141362238bf80c34dcf4` |
| commissioning `gardencontrol-commissioning-0.2.0.bin` | 0x6d1f0 (446 960 B) | 86% | `f6980559673686386b5515bd49077e56f25d5338eaa626c081e311cb15ccc6f9` |
| wariant kontrolny `CONFIG_GC_MODBUS_ENABLE=y` (poza `dist/`) | 0xc72e0 | 74% | — |

- Bootloader 0x5020 B (37% wolne); `bootloader.bin`, `partition-table.bin` i `ota_data_initial.bin` są bajtowo identyczne z wydaniem 0.1.0.
- Ostrzeżenia kompilacji: 0 (cały log builda, oba obrazy i wariant Modbus).
- `dist/0.2.0/`: `sha256sum -c SHA256SUMS` → 12/12 OK; `manifest.json`: `version 0.2.0`, `git_commit f32efde7fde568eac384eb41cf54afbd3ef74c58`, `git_dirty false`, `status UNVERIFIED_HARDWARE`; dołączony `THIRD_PARTY_NOTICES.md`.
- Zgodność z końcowym commitem: commity po `f32efde` zmieniają wyłącznie dokumentację (`git diff --name-only f32efde HEAD`), więc obrazy odpowiadają kodowi na `HEAD`.
- **Kontrolna przebudowa (2026-12-11):** `scripts/build.sh --clean` na commicie `0a7705a` (drzewo czyste poza nieśledzonym `.claude/`). Wszystkie 10 plików `.bin` i `.elf` obu obrazów jest **bajtowo identycznych** z `dist/0.2.0` (`cmp`), 0 ostrzeżeń. Build jest odtwarzalny; oryginalny katalog `dist/0.2.0` (manifest z commitem kodu `f32efde`) został zachowany bez zmian, `sha256sum -c SHA256SUMS` → 12/12 OK.


## 7. Ryzyka pozostałe

| # | Ryzyko | Priorytet | Ograniczenie / co dalej |
|---|---|---|---|
| R1 | HW-1: przekaźniki mogą być ON od resetu MCU do `board_early_init()`; przy panic/WDT także na czas zapisu core dump (RST-3). TCA9554 nie ma linii reset | Wysoki | Tylko sprzętowo: pomiar HIL-03/04/05 (`restart_raw`, EN, panic, wdt) i niezależne odcięcie zasilania zaworów lub zawór główny NC. Opcjonalnie hook bootloadera |
| R2 | Brak jakiejkolwiek walidacji na urządzeniu: piny, polaryzacje, czasy, pamięć, sieć, RTC, OTA/rollback, priorytety zadań | Wysoki | Checklista HIL-01…HIL-20 |
| R3 | Odczyt rejestru ekspandera nie potwierdza stanu styków; sklejony styk jest niewykrywalny | Wysoki (instalacyjny) | Niezależne odcięcie wody; czujnik przepływu (P1) |
| R4 | MEM-2/PERF-4: szczyty sterty oszacowane, nie zmierzone; nieudana alokacja kończy się abortem (C++ bez wyjątków) | Średni | Licznik `alloc_failures` i `heap_min_free`, pomiar w HIL-12/17 z maksymalną konfiguracją |
| R5 | Modbus: moduł nie ma watchdoga, przekaźniki bistabilne pamiętają stan; RS485-4/5/6/7 częściowo; zapis zablokowany | Średni | HIL-13, potem decyzja o odblokowaniu (ADR-023) |
| R6 | API-3: host w LAN może wywołać globalny backoff logowania; HTTP/MQTT bez TLS (API-8, MQTT-4) | Średni | Zaufana sieć/VLAN, ACL brokera; backoff per IP — backlog |
| R7 | DEAD-3 / ADR-019: latencja STOP pod obciążeniem sieci i przy kasowaniu flash niezmierzona | Średni | HIL-12, HIL-16 |
| R8 | RACE-3: w ESP-IDF timeout `condition_variable` liczony zegarem ściennym; skok SNTP wstecz w mikrosekundowym oknie może wydłużyć oczekiwanie silnika i wywołać reset TWDT | Niski | Prymitywy FreeRTOS w pętli silnika (backlog) |
| R9 | PWR-1: konfiguracja jest najpierw stosowana, potem zapisywana — zanik zasilania między tymi krokami przywraca poprzednią wersję | Niski | Zapis A/B gwarantuje spójną (starą lub nową) wersję |
| R10 | SCHED-4, SCHED-3, SCHED-9: niektóre pominięte starty nie są logowane per program; znacznik startu zapisywany ≈ 100 ms po starcie | Niski | Ogólne zdarzenie `time_jump_forward` jest logowane; backlog |
| R11 | PERF-5: konfiguracja o maksymalnych rozmiarach przekracza limit 24 KB | Niski | Świadomie (pamięć); w praktyce typowe instalacje mają < 10 KB |
| R12 | ARCH-6/8/11, MEM-5/6/7, PERF-6/7, API-5, PWR-3, HW-4, HW-5 (częściowo), ARCH-14 (częściowo) | Niski | Lista w rozdz. 3; backlog |
| R13 | LIC-1: brak licencji projektu | Średni (prawny) | Decyzja właściciela (rozdz. 8) |

## 8. Decyzje właściciela i warunki przed produkcją

Decyzje (nieblokujące dla prac stołowych):
- **LIC-1:** licencja własnego kodu GardenControl (np. MIT lub Apache-2.0) albo pozostawienie go jako prywatnego. Licencje komponentów zewnętrznych są spełnione przez `THIRD_PARTY_NOTICES.md` w paczce.
- Czy instalacja ma zawór główny NC lub niezależny wyłącznik zasilania zaworów (warunek dopuszczenia do prób z wodą, R1/R3)?
- Czy testować MQTT z urządzeniem na osobnym brokerze w LAN (HIL-18)?

Warunki konieczne przed jakąkolwiek deklaracją gotowości produkcyjnej:
1. HIL-01…HIL-20 wykonane z dowodami (log, zdjęcie, pomiar), w tym zachowanie wszystkich 8 przekaźników przy power-on, resecie, bootloaderze, panic, WDT i brownout.
2. Latencja STOP zmierzona na stykach pod obciążeniem HTTP/MQTT i przy kasowaniu flash.
3. Pomiar pamięci przy maksymalnych żądaniach bez `alloc_failures`.
4. Niezależne odcięcie wody sprawdzone w instalacji.
5. Próba hydrauliczna pojedynczej sekcji pod nadzorem (docs/TESTING.md, „Odbiór hydrauliczny”).
6. Dla Modbus dodatkowo: HIL-13 i osobna decyzja o odblokowaniu zapisów.

Do czasu spełnienia tych warunków wydanie 0.2.0 pozostaje **UNVERIFIED_HARDWARE**.
