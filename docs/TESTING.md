# Testy i kryteria odbioru

## Testy hosta (obowiązkowe bez sprzętu)
Używaj deterministycznego zegara i fake HAL. Testy mają sprawdzać inwarianty, nie tylko wywołania funkcji.
- [ ] Boot bez konfiguracji, poprawna/niepoprawna konfiguracja, restart po aktywnym cyklu: brak ON, rozbrojenie.
- [x] Po zaniku zasilania (ADR-040, `tests/test_power_loss.cpp`): domyślnie rozbrojony i zdarzenie `interrupted`; uzbrojenie tylko po `poweron`/`brownout`, nie z rozbrojenia, serwisu, FAULT ani przy innej konfiguracji; czekanie na ustabilizowane wejścia, wciśnięte lub nieczytelne STOP; wznowienie z pozostałym czasem, czekanie na zegar, termin zachowany przy drugim zaniku, przekroczony limit, STOP, zmiana konfiguracji, deszcz, limit 3 wznowień; format rekordu. Symulator: restart procesu = `poweron`. Na płytce: HIL-28.
- [x] Szybki test sekcji (ADR-041, `tests/test_service_test.cpp`): kolejność konfiguracji, pominięcie wyłączonych, brak przerwy `gap_s` przy break-before-make (nigdy dwie sekcje naraz), limit `max_s` sekcji, zawór główny otwarty do końca, odmowy (poza trybem serwisowym, zajęty, zły czas, brak sekcji), przerwanie, STOP, FAULT w trakcie, REST i postęp w `status`.
- [x] Cycle & Soak (ADR-042, `tests/test_cycle_soak.cpp`, `tests/test_power_loss.cpp`): walidacja pól i budżetu cyklu, równy podział, oś czasu z przeplataniem i bez, zawór główny zamknięty w fazie `soak`, przebiegi się nie mieszają, ręczny start bez podziału, odmowa zmiany konfiguracji w trakcie, status i historia, rekord zaniku zasilania z cyklami, pełne wsiąkanie po wznowieniu.
- [x] Reguły dni podlewania i okres w roku (ADR-047, `tests/test_schedule_rules.cpp`): odstęp liczony od daty (miesiące, 29 lutego, DST), dni parzyste i nieparzyste, okres z oboma końcami i przez Nowy Rok, najbliższy start do roku naprzód, start ręczny poza okresem, walidacja dat.
- [x] Korekty (ADR-048, `tests/test_adjust.cpp`): iloczyn globalna × miesiąc × sekcja, miesiąc według czasu lokalnego, brak zegara, 0%, limit `max_s`, budżet cyklu i kolejki w miesiącu z najwyższym procentem.
- [x] Liczniki eksploatacyjne (ADR-043, `tests/test_usage.cpp`): załączenia i czas pracy przekaźnika, sekcji i zaworu głównego, sekcja przeniesiona na inne wyjście, wyjście z ON przez niezgodność odczytu, zapis/odczyt rekordu i odrzucenie uszkodzonego, zapis najwyżej co minutę, daty bez zegara, zerowanie (tylko sesja hasła), REST z czasem trwającego załączenia.
- [ ] Manual start/stop, timeout, min/max, nieznane ID, disabled, ujemne/zerowe/za duże czasy, powtórzony command ID, pełna kolejka i STOP.
- [ ] Sekwencja dwóch sekcji, break-before-make, master valve, konflikty i kolejka; zakaz jednoczesnych sekcji; błąd przy OFF i unknown blokuje następny start.
- [ ] Harmonogram dni tygodnia, wiele startów, DST w obu kierunkach, RTC invalid, skok NTP do przodu/tyłu, restart w zaplanowanym oknie, deduplikacja, brak catch-up.
- [ ] Awaria I2C/driver, timeout Modbus, utrata MQTT i LAN, watchdog/restart symulowany, awaria storage, stale data z czujnika, przepływ poza progami (gdy P1).
- [ ] Import konfiguracji: duplikat wyjścia, master conflict, poza zakresem, zły schema, przerwany zapis, limit rozmiaru, zachowanie starej poprawnej wersji.
- [ ] API auth, brak CSRF (jeśli cookie), XSS escaping nazw, błędny JSON, limity i błędne żądania, STOP przez API/MQTT bez omijania engine.
- [ ] MQTT discovery, LWT, reconnect, retained start odrzucony, duplicate QoS1, stare komendy, broker restart; osobny testowy broker i namespace.
- [ ] UI: ręczny cykl, konfiguracja programu, odliczanie, alarm, STOP, nieznane wartości, widok mobilny, brak CDN; w symulatorze wszystkie dane przykładowe jasno oznaczone.
- [ ] Test długotrwały/obciążeniowy: kolejki, pamięć, brak blokowania STOP przy historii i sieci; na hoście ASan/UBSan jeśli możliwe.
- [ ] ESP-IDF build: poprawny target esp32s3, rozmiar binariów i partycji, brak nakładania partycji, commissioning i normalny obraz; wszystkie wyniki zapisane.

## Realizacja (od v0.2.0)
- `scripts/test.sh` uruchamia kolejno: testy jednostkowe `gc_tests` (zwykłe, ASan+UBSan, TSan), `node --check` dla JS, zgodność tekstów panelu z kodami firmware (`tests/js/check_panel_texts.mjs`), symulacje awarii `tests/integration/test_fault_sim.py` (symulator `--outputs 16 --modbus` na 127.0.0.1:18124: moduł RS485 offline w trakcie podlewania, błędy CRC, moduł potwierdzający zapis bez przełączenia, awaria odczytu lokalnych wyjść, restart w trakcie podlewania) oraz test E2E MQTT z izolowanym brokerem amqtt.
- Sygnalizacja (dioda RGB, brzęczyk; od 0.3.0): `tests/test_signals.cpp` — konfiguracja i walidacja, priorytety stanów diody, jasność i cisza nocna, wzorce dźwięków, powtarzanie alarmu do potwierdzenia, ograniczona kolejka, runner z prawdziwym silnikiem (STOP), pole `signals` i `POST signals/test` w API. Sprzęt (kolory, kolejność GRB, typ brzęczyka): HIL-24/25.
- Wyświetlacz OLED (od 0.6.0, ADR-061): `tests/test_display.cpp` — konfiguracja, rysowanie i polskie znaki, wybór i pierwszeństwo ekranów, wygaszanie i budzenie, jasność nocna, odłączenie i powrót panelu, wszystkie ekrany w PL i EN, REST. `check_panel_texts.mjs` pilnuje, żeby każdy alarm miał tekst na ekranie.
- Przycisk uzbrojenia (od 0.5.0, ADR-045): `tests/test_arm_button.cpp` — przytrzymanie, jedna próba na wciśnięcie, pierwszeństwo STOP, przycisk zablokowany / po błędzie odczytu / świeżo przypisany, odmowy (FAULT, aktualizacja, serwis w trakcie pracy), dioda i dźwięk także w ciszy nocnej. Sprzęt: HIL-32.
- Deszcz w trakcie programu (od 0.6.0, ADR-053): `tests/test_rain_interrupt.cpp` — opóźnienie, krótkie zadziałania, przebiegi ręczne, ręczna sekcja w kolejce, kilka przebiegów naraz, zawór główny, przerwa między sekcjami, wsiąkanie, nieczytelny czujnik, wyłączenie opcji, brak wznowienia po zaniku zasilania, konfiguracja i status. Sprzęt: HIL-35.
- RS485 (od 0.6.0, ADR-052): `tests/test_rs485.cpp` — ramki z dokumentacji producenta, echo transceivera, odpytywanie, utrata i powrót modułu, zmiana ustawień, wyszukiwanie (tylko FC03/FC04, żadnego zapisu), nadawanie adresu (wolny adres, zajęte i pomijane, dwa moduły pod jednym adresem, moduł przekaźników, brak potwierdzenia, zmiana ustawień w trakcie; ADR-056), walidacja konfiguracji, REST. W symulatorze moduł analogowy pod adresem 1 i nieobsługiwane urządzenie pod adresem 5, awaria i drugi nowy moduł (`second`) przez `POST sim/rs485`. UART, transceiver i prawdziwy moduł: HIL-34.
- Czujniki na modułach RS485 (od 0.6.0, ADR-054): `tests/test_sensors.cpp` — przeliczanie prądu na ciśnienie i zaokrąglanie, korekta zera, granice przerwy i końca zakresu, zakres wejścia modułu, utrata i powrót modułu, wyłączony odczyt, walidacja konfiguracji, REST. W symulatorze prąd ustawia `POST sim/rs485` (`channel`, `value` w µA). Prawdziwy czujnik i ciśnienie: HIL-36.
- Ciśnienie w serwerze (od serwera 0.6.0, ADR-055): `server/backend/tests/test_sensors.py` (zapis minut i sekcji, przerwy, agregacja, usuwanie starych danych, utrata łączności), `server/frontend/src/lib/__tests__/sensors.test.ts` i `tests/integration/test_server_sim.py` z symulatorem modułu analogowego przy włączonym MQTT.
- Dowolny czujnik 4–20 mA (od 0.6.0-rc.5, ADR-057):
  - `tests/test_sensors_v1.cpp` — kontrakt ciśnienia z 0.6.0-rc.4 widziany z zewnątrz (zapis, restart, zaokrąglanie w całym zakresie prądu, granice), napisany i uruchomiony przed zmianą kodu.
  - `tests/test_sensors_linear.cpp` — wartości odniesienia, granice 3599–20000 µA w obu trybach prądowych, walidacja, wygładzanie raz na próbkę, alarmy i histereza, utrata i powrót modułu, starszy klient, największa konfiguracja płytki, MQTT, discovery i sprzątanie po restarcie.
  - `tests/integration/test_sensors_sim.py` (etap `mqtt`) — symulator `--sensors-demo` i izolowany broker: dodanie sondy, awarie, alarm w trakcie podlewania, STOP, restart, encja usunięta bez połączenia. Prawdziwe przetworniki: HIL-37.
  - Serwer: migracja bazy ze schematu 3 z danymi, serie po zmianie typu lub jednostki, sekcja przypisana a pracująca (`server/backend/tests/test_sensors.py`); dodanie czujnika tokenem i alarm (`test_server_sim.py`).
- Przerwy w zapisie flash podczas aktualizacji (od 0.5.0, ADR-046): `tests/test_ota.cpp` — najdłuższy ciąg zapisów bez przerwy przy obrazie 1,2 MB i 30 ms na sektor. Host nie odtwarza watchdoga ani obciążenia rdzeni; na płytce: HIL-33.
- Testy regresji ustaleń audytu v0.1.0: `tests/test_audit_regressions.cpp` (każdy test odtwarzał błąd przed poprawką). Wyniki: [`AUDIT_REPORT.md`](AUDIT_REPORT.md) i `docs/STATUS.md`.

## GardenControl Server (od 0.3.0)
- `server/backend/tests` (pytest, `.venv-server`): uwierzytelnianie i role, CSRF/Origin/Host, limity logowania, rejestracja z kontrolą tożsamości, polecenia (REST i MQTT z fałszywym łączem: potwierdzenia, odrzucenia, brak potwierdzenia bez ponowień, STOP wieloma kanałami), synchronizacja historii (luki, reset historii → nowa epoka, cykle), konfiguracja (konflikt, przeniesienie, `busy` → ponowienie, błędy pól), alarmy i powiadomienia, statystyki/koszty, kalendarz z DST, pogoda (brak ruchu sieciowego przy wyłączonej), kopie bez sekretów i walidacja przywracania, rejestr firmware (magia obrazu, deskryptor, chip), mapa (odrzucenie SVG), WebSocket z kontrolą Origin, odporność na śmieci z MQTT i ograniczenie wykrywania.
- `tests/integration/test_server_sim.py`: broker amqtt + 2 symulatory (`--device-id`) + proces serwera, wszystko na 127.0.0.1; scenariusze normalne i awarie (broker, serwer, restart i awaria sterownika). Wiadomości MQTT walidowane schematami `shared/protocol/`.
- UI: `npm run typecheck`, `npm run build`; sprawdzenie ręczne w Playwright (desktop 1280 px, telefon 390 px, tryb ciemny).
- `scripts/test.sh` uruchamia testy serwera, gdy istnieje `.venv-server`; UI: `npm run typecheck` + vitest (`server/frontend/src/lib/__tests__`), gdy istnieją `node_modules`.

## CI (GitHub Actions) i uruchamianie jak w CI
- `scripts/setup-dev.sh` przygotowuje wszystkie środowiska z plików blokad; `scripts/test.sh --only unit,asan,tsan,js,fault,mqtt,server,server-e2e,frontend` wybiera etapy; `GC_TEST_STRICT=1` zamienia pominięcia (brak venv/node_modules) w błąd — tak działa CI.
- Analiza statyczna: `scripts/lint.sh` (ruff, shellcheck, clang-tidy, actionlint, zizmor, przypięcia akcji, compose). Skany: `scripts/security-scan.sh secrets|deps|image`.
- Opis pipeline'u, wydań i instalatora: `docs/CI_CD.md`.

## HIL po dostawie — na odłączonych zaworach
Stan 2026-12-19 — bramka zaliczona dla 0.4.0, 0.4.1 i 0.5.0 (pełne wyniki: `HARDWARE_VALIDATION.md` rozdz. 5, raporty `docs/hil-reports/`): `[x]` wykonane na płytce, `[~]` częściowo, `[ ]` nie wykonane.
- [x] Rewizja PCB (nie nadrukowana), model, moduł WROOM-1U, zasilanie (USB i 4,5–24 V z zasilacza regulowanego, HIL-06), Flash/PSRAM, port USB i backup.
- [x] Sprawdzenie wszystkich 8 przekaźników (miernik/bezpieczne obciążenie testowe), COM–NO i aktywna polaryzacja; OFF na power-on, reset, watchdog, brownout; w trybie pobierania i przy awarii I2C przekaźnik zostaje włączony (HIL-04 przyjęte jako ograniczenie, HIL-07). Nie prowokuj awarii elektrycznych przez zwarcia; bezpieczne metody laboratoryjne.
- [x] Każde DI ze zgodnym źródłem sygnału, odwrócenie i debounce; wejście deszczu. Częstotliwość dla przepływomierza — brak przepływomierza.
- [~] W5500 DHCP, rozłączenie kabla i RST (HIL-10), Wi-Fi (HIL-27), SNTP/RTC (bez baterii RTC — podtrzymanie niesprawdzone, HIL-11), SD obecność/wyjęcie (obsługa niezaimplementowana). RS485 z rzeczywistym slave — nie (poza zakresem).
- [x] Przy obciążeniu UI/MQTT i odpytywaniu z serwera co 1 s sprawdź deadline i STOP, zmierz realny czas wyłączenia (HIL-12, HIL-23). Nie deklaruj gwarancji na podstawie odczytu rejestru.
- [ ] Modbus: utrata A/B, restart master/slave, weryfikacja lokalnego timeoutu i niezależnego odcięcia zanim moduł steruje wodą (poza zakresem wersji stabilnej, ADR-035).
- [~] OTA (od 0.4.0, HIL-26; logika w `tests/test_ota.cpp`): poprawny obraz z panelu i z serwera, odmowy, brak aktywacji przekaźników — zrobione; przerwany update i rollback — nie (zamknięte decyzją właściciela). Przy połączonym MQTT — HIL-33 pass (od 0.5.0-rc.5, ADR-046). Bez modyfikacji eFuse.
- [x] Funkcje 0.5.0 (bez zaworów): zanik zasilania (HIL-28, z ograniczeniem ADR-050), szybki test i Cycle & Soak (HIL-29), liczniki (HIL-30), MQTT w czasie podlewania (HIL-31), przycisk uzbrojenia i kolory trybów (HIL-32).

## Odbiór hydrauliczny (dopiero po HIL)
Sprawdź zasilacz, izolowany transformator, obciążenie indukcyjne, bezpieczniki, niezależne odcięcie, konfigurację zaworów. Test pojedynczej sekcji pod nadzorem, STOP i odcięcie ręczne, następnie master i harmonogramy. Skalibruj przepływ i ciśnienie. Nie uzbrajaj automatyki przy nierozwiązanym ryzyku otwarcia zaworu po awarii.

## Raport
Dla każdego testu: ID, środowisko i wersja, polecenie/metoda, expected, actual, pass/fail/not-run, dowód (log/plik), data. Test hosta nie zastępuje HIL. Wszystkie nieprzeprowadzone testy wyraźnie oznaczone. Zapisz wyniki w `docs/STATUS.md` i `docs/HARDWARE_VALIDATION.md`.
