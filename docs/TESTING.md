# Testy i kryteria odbioru

## Testy hosta (obowiązkowe bez sprzętu)
Używaj deterministycznego zegara i fake HAL. Testy mają sprawdzać inwarianty, nie tylko wywołania funkcji.
- [ ] Boot bez konfiguracji, poprawna/niepoprawna konfiguracja, restart po aktywnym cyklu: brak ON, rozbrojenie.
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

## Realizacja (v0.2.0)
- `scripts/test.sh` uruchamia kolejno: testy jednostkowe `gc_tests` (zwykłe, ASan+UBSan, TSan), `node --check` dla JS, symulacje awarii `tests/integration/test_fault_sim.py` (symulator `--outputs 16 --modbus` na 127.0.0.1:18124: moduł RS485 offline w trakcie podlewania, błędy CRC, moduł potwierdzający zapis bez przełączenia, awaria odczytu lokalnych wyjść, restart w trakcie podlewania) oraz test E2E MQTT z izolowanym brokerem amqtt.
- Sygnalizacja (dioda RGB, brzęczyk; od 0.3.0): `tests/test_signals.cpp` — konfiguracja i walidacja, priorytety stanów diody, jasność i cisza nocna, wzorce dźwięków, powtarzanie alarmu do potwierdzenia, ograniczona kolejka, runner z prawdziwym silnikiem (STOP), pole `signals` i `POST signals/test` w API. Sprzęt (kolory, kolejność GRB, typ brzęczyka): HIL-24/25.
- Testy regresji ustaleń audytu v0.1.0: `tests/test_audit_regressions.cpp` (każdy test odtwarzał błąd przed poprawką). Wyniki: [`AUDIT_REPORT.md`](AUDIT_REPORT.md) i `docs/STATUS.md`.

## GardenControl Server (0.3.0-dev)
- `server/backend/tests` (pytest, `.venv-server`): uwierzytelnianie i role, CSRF/Origin/Host, limity logowania, rejestracja z kontrolą tożsamości, polecenia (REST i MQTT z fałszywym łączem: potwierdzenia, odrzucenia, brak potwierdzenia bez ponowień, STOP wieloma kanałami), synchronizacja historii (luki, reset historii → nowa epoka, cykle), konfiguracja (konflikt, przeniesienie, `busy` → ponowienie, błędy pól), alarmy i powiadomienia, statystyki/koszty, kalendarz z DST, pogoda (brak ruchu sieciowego przy wyłączonej), kopie bez sekretów i walidacja przywracania, rejestr firmware (magia obrazu, deskryptor, chip), mapa (odrzucenie SVG), WebSocket z kontrolą Origin, odporność na śmieci z MQTT i ograniczenie wykrywania.
- `tests/integration/test_server_sim.py`: broker amqtt + 2 symulatory (`--device-id`) + proces serwera, wszystko na 127.0.0.1; scenariusze normalne i awarie (broker, serwer, restart i awaria sterownika). Wiadomości MQTT walidowane schematami `shared/protocol/`.
- UI: `npm run typecheck`, `npm run build`; sprawdzenie ręczne w Playwright (desktop 1280 px, telefon 390 px, tryb ciemny).
- `scripts/test.sh` uruchamia testy serwera, gdy istnieje `.venv-server`; UI: `npm run typecheck` + vitest (`server/frontend/src/lib/__tests__`), gdy istnieją `node_modules`.

## CI (GitHub Actions) i uruchamianie jak w CI
- `scripts/setup-dev.sh` przygotowuje wszystkie środowiska z plików blokad; `scripts/test.sh --only unit,asan,tsan,js,fault,mqtt,server,server-e2e,frontend` wybiera etapy; `GC_TEST_STRICT=1` zamienia pominięcia (brak venv/node_modules) w błąd — tak działa CI.
- Analiza statyczna: `scripts/lint.sh` (ruff, shellcheck, clang-tidy, actionlint, zizmor, przypięcia akcji, compose). Skany: `scripts/security-scan.sh secrets|deps|image`.
- Opis pipeline'u, wydań i instalatora: `docs/CI_CD.md`.

## HIL po dostawie — na odłączonych zaworach
Stan 2026-12-13 (pełne wyniki: `HARDWARE_VALIDATION.md` rozdz. 5): `[x]` wykonane na płytce, `[~]` częściowo, `[ ]` nie wykonane.
- [~] Rewizja PCB, model, zasilanie, Flash/PSRAM, port USB i backup. (brak: rewizja PCB i napis na module)
- [~] Sprawdzenie wszystkich 8 przekaźników (miernik/bezpieczne obciążenie testowe), COM–NO i aktywna polaryzacja; czy OFF na power-on, reset, bootloader, watchdog, brownout, awaria I2C; uwzględnij pozostawiony stan ekspandera. Nie prowokuj awarii elektrycznych przez zwarcia; bezpieczne metody laboratoryjne.
- [~] Każde DI ze zgodnym źródłem sygnału, odwrócenie i debounce; częstotliwość dla przepływomierza (jeśli używany).
- [~] W5500 DHCP i rozłączenie kabla, Wi-Fi (od 0.4.0-dev, HIL-27; konfiguracja w `tests/test_wifi.cpp`), SNTP/RTC i podtrzymanie po odłączeniu zasilania, RS485 z rzeczywistym slave, SD brak/wyjęcie/odzysk.
- [x] Przy obciążeniu UI/MQTT sprawdź deadline i STOP, zmierz realny czas wyłączenia. Nie deklaruj gwarancji na podstawie odczytu rejestru.
- [ ] Modbus: utrata A/B, restart master/slave, weryfikacja lokalnego timeoutu i niezależnego odcięcia zanim moduł steruje wodą.
- [ ] OTA (od 0.4.0-dev, HIL-26; logika w `tests/test_ota.cpp`): przerwany update, rollback, poprawny obraz, brak aktywacji zaworów, odzysk USB. Bez modyfikacji eFuse.

## Odbiór hydrauliczny (dopiero po HIL)
Sprawdź zasilacz, izolowany transformator, obciążenie indukcyjne, bezpieczniki, niezależne odcięcie, konfigurację zaworów. Test pojedynczej sekcji pod nadzorem, STOP i odcięcie ręczne, następnie master i harmonogramy. Skalibruj przepływ i ciśnienie. Nie uzbrajaj automatyki przy nierozwiązanym ryzyku otwarcia zaworu po awarii.

## Raport
Dla każdego testu: ID, środowisko i wersja, polecenie/metoda, expected, actual, pass/fail/not-run, dowód (log/plik), data. Test hosta nie zastępuje HIL. Wszystkie nieprzeprowadzone testy wyraźnie oznaczone. Zapisz wyniki w `docs/STATUS.md` i `docs/HARDWARE_VALIDATION.md`.
