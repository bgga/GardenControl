# Status projektu GardenControl

Ostatnia aktualizacja: 2026-12-10 (sesja 1, przed dostawą płytki)
Status wydania **0.1.0**: **UNVERIFIED_HARDWARE / READY_FOR_BENCH_TESTS** — oba obrazy ESP32-S3 zbudowane, testy hosta zaliczone; **żaden** element nie był uruchomiony na fizycznej płytce. To nie jest wydanie produkcyjne. Nie podłączać elektrozaworów przed przejściem bramki HIL (docs/HARDWARE_VALIDATION.md).

## Fazy sesji 1
| Faza | Zakres | Stan |
|---|---|---|
| 0 | Audyt źródeł, profil sprzętu, toolchain, ADR | ukończona |
| 1 | Rdzeń: model, walidacja, silnik, SafeOutputs, scheduler, TZ, fake HAL, testy | ukończona |
| 2 | Adapter Waveshare (TCA9554, DI, PCF85063, W5500, NVS), build esp32s3, commissioning | ukończona (bez HIL) |
| 3 | API/auth/konfiguracja, WWW, MQTT/HA, sieć na urządzeniu | ukończona (urządzenie: tylko kompilacja) |
| 4 | Symulator, testy E2E, artefakty `dist/`, skrypty, dokumentacja | ukończona |
| 5 | P1: trwała historia, deszcz, wejście STOP, Modbus RTU (rdzeń + symulator) | ukończone; przepływ, SD, OTA — nie rozpoczęte |

## Stan funkcji
Poziomy (ROADMAP): not implemented / implemented / host-tested / compiled / hardware-validated. „Symulator” = sprawdzone ręcznie lub testem E2E w symulatorze na tym samym rdzeniu. **hardware-validated: nic.**

| Obszar (REQUIREMENTS) | Stan | Dowód |
|---|---|---|
| Silnik: jeden właściciel stanu, kolejka + priorytetowy STOP, tryby disarmed/auto/manual/service/fault, zatrzask awarii, potwierdzanie alarmów | host-tested, compiled | `test_engine.cpp`, `test_controller.cpp` (także TSan) |
| SafeOutputs: jedna sekcja naraz, break-before-make, twardy limit ON (supervisor), UNKNOWN blokuje starty, readback | host-tested, compiled | `test_safe_outputs.cpp`, `test_controller.cpp` |
| Sekcje: start ręczny z czasem, stop, odliczanie, `request_id`, duplikaty nie przedłużają, przerwa między sekcjami, master valve | host-tested, symulator, compiled | `test_controller.cpp`, `test_api.cpp` |
| Programy: kroki, dni tygodnia, wiele godzin, korekta %, kolejka, deduplikacja, następny start | host-tested, symulator, compiled | `test_scheduler.cpp` |
| Czas: Europe/Warsaw (POSIX TZ), DST w obie strony, brak catch-up, skoki czasu, nieważny czas → brak startów | host-tested | `test_tz_crypto.cpp`, `test_scheduler.cpp` |
| SNTP → zegar ważny, zapis do RTC PCF85063, RTC → czas przy starcie | compiled | `net.cpp`, `board.cpp` |
| HAL: TCA9554 (bezpieczna sekwencja init, re-init po POR, readback), DI GPIO4–11, symulacja 8–32 wyjść | compiled / symulator | `drivers.cpp`, `simulator --outputs 32` |
| Wejścia: NO/NC, debounce, czujnik deszczu (P1), przycisk STOP (P1) | host-tested, compiled | `test_controller.cpp`, `test_scheduler.cpp` |
| Konfiguracja: walidacja atomowa, revision, zapis A/B z CRC, odzysk, eksport/import bez sekretów, reset z potwierdzeniem | host-tested, symulator, compiled | `test_config.cpp`, `test_storage.cpp`, `test_api.cpp` |
| Uwierzytelnianie: kod setup z konsoli, PBKDF2, sesje Bearer, backoff, zmiana hasła | host-tested, symulator, compiled | `test_api.cpp` |
| REST API v1 (docs/API.md), limity, rate limit, nagłówki bezpieczeństwa | host-tested, symulator, compiled | `test_api.cpp`, curl |
| Panel WWW PL/EN (pulpit, sekcje, programy, historia, konfiguracja, system/diagnostyka, STOP) | symulator (Playwright 1280 px i 390 px), compiled (gzip w obrazie) | `web/` |
| MQTT + HA Discovery, LWT, odrzucanie retained/dup/okna/stale, brak `switch` | host-tested, E2E z brokerem amqtt w symulatorze, compiled (esp-mqtt) | `test_mqtt.cpp`, `tests/integration/test_mqtt_sim.py` |
| Ethernet W5500 (DHCP/statyczny, hostname), HTTP server na urządzeniu | compiled | `eth.cpp`, `net.cpp` |
| Historia: RAM + trwała w partycji `history` (P1), stronicowanie | host-tested, symulator (restart), compiled | `test_history.cpp` |
| Commissioning: REPL, `relay_pulse`, `reset_test`, `di`, `rtc`, `eth`, `i2c_scan` | compiled | `commissioning.cpp` |
| Bezpieczny start: wyjścia OFF przed wszystkim, zawsze rozbrojony, brak wznowienia cyklu | host-tested (rdzeń), compiled (płytka) | `test_controller.cpp` „boot: …” |
| Modbus RTU master + sterownik Waveshare Modbus RTU Relay (V3) | host-tested, symulator (`--modbus`); **na urządzeniu niepodłączony** (ADR-022) | `test_modbus.cpp` |
| Przepływomierz, ciśnienie, microSD, OTA przez WWW, Wi-Fi, mDNS, TLS, role | not implemented | — |

## Wyniki testów (2026-12-10, rzeczywiste przebiegi na commicie `ecb88fc`)
Polecenie: `scripts/test.sh` (szczegóły i sumy SHA256 artefaktów: RELEASE_NOTES.md).
- Testy jednostkowe hosta: **83/83 OK** w trzech wariantach: zwykły Debug, ASan+UBSan (`-fno-sanitize-recover=all`), TSan.
- `node --check` dla `web/app.js` i `web/i18n.js`: OK.
- Test E2E MQTT (`tests/integration/test_mqtt_sim.py`, amqtt 0.12.2 na 127.0.0.1): **PASS** (20 asercji).
- Ręcznie w symulatorze (Playwright): setup hasła, pulpit z odliczaniem, STOP („Zatrzymano wszystko (0 ms)”), edytor konfiguracji (zapis rewizji), nazwa z HTML wyświetlana dosłownie, restart w trakcie podlewania → rozbrojony i wyjścia OFF, wstrzyknięcie awarii rejestru → `supervisor_readback_mismatch` i tryb `fault`, historia po restarcie symulatora zachowana.
- Symulator `--modbus`: zapis/odczyt przez symulowaną magistralę 9600 bit/s, utrata modułu → `fault` + `unknown`, przekaźnik bistabilny pozostaje ON, po przywróceniu magistrali wyjście wyłączone; latencja STOP przy odłączonym module 400–540 ms.
- Build ESP-IDF v5.5.6 (`scripts/build.sh --clean`, dwukrotnie): sterownik `0xbed90` B (75% partycji 3 MB wolne), commissioning `0x6cf50` B (86% wolne), bootloader `0x5020` B; DIRAM statycznie 22%; 0 ostrzeżeń kompilacji w kodzie projektu; pliki `.bin` identyczne bit w bit w obu przebiegach (`CONFIG_APP_REPRODUCIBLE_BUILD`).
- Przegląd bezpieczeństwa (ręczny): tokeny z DRBG SHA-256 z ziarnem z entropii sprzętowej (`bootloader_random`), porównania w stałym czasie, brak `innerHTML`/`eval` w UI, CSP bez inline, `base_topic` bez wildcardów, sekrety poza eksportem i logami, symulator tylko loopback. Uwagi: brak kontroli nagłówka `Host` (DNS rebinding ograniczony wymogiem tokenu), brak TLS.

## Polecenia
```bash
scripts/setup-toolchain.sh        # jednorazowo: ESP-IDF v5.5.6 do .toolchain/ (bez sudo)
python3 -m venv .venv && .venv/bin/pip install cmake==3.31.6 ninja==1.11.1.4   # narzędzia hosta
scripts/test.sh [--quick]         # testy hosta (+ASan/UBSan, TSan, JS, MQTT E2E)
scripts/build.sh [--clean]        # oba obrazy + dist/<wersja>/ (nie flashuje)
scripts/run-simulator.sh          # symulator: http://127.0.0.1:18080/ (dane: ./sim-data)
scripts/run-simulator.sh --outputs 16 --modbus   # + symulowany moduł Modbus mb1
scripts/mqtt-test-broker.sh       # testowy broker 127.0.0.1:18883
```
Dostęp do symulatora z innego komputera: `ssh -L 18080:127.0.0.1:18080 <użytkownik>@<serwer>`, potem http://127.0.0.1:18080/. Kod setup wypisuje symulator na stdout przy pierwszym starcie (pusty `sim-data/`).

## Artefakty
`dist/0.1.0/` (lokalnie, ignorowane przez Git): `controller/` i `commissioning/` (bootloader, partition-table, ota_data_initial, aplikacja `.bin` + `.elf`, `flasher_args.json`, `sdkconfig`), `manifest.json` (adresy z `flasher_args.json`, SHA256, rozmiary, wersja toolchainu, commit), `SHA256SUMS`, `FLASHING.md`. Weryfikacja: `cd dist/0.1.0 && sha256sum -c SHA256SUMS`.

## Środowisko (sprawdzone 2026-12-10)
- Debian 13 x86_64, gcc/g++ 14.2.0, Python 3.13.5, Node 24 (tylko `node --check`), ASan/UBSan/TSan.
- `.venv`: cmake 3.31.6, ninja 1.11.1.4. `.venv-mqtt`: amqtt 0.12.2 (lock: `tools/mqtt-test/requirements.lock`).
- ESP-IDF v5.5.6 (`880a203a…`) w `.toolchain/esp-idf`, xtensa-esp-elf esp-14.2.0_20260121 w `.toolchain/espressif`.
- Docker rootful dostępny, **nieużywany** (ADR-015). Port 8080 zajęty na hoście → symulator 18080.

## Ryzyka i ograniczenia (otwarte)
1. **TCA9554 nie ma linii reset**: przekaźnik może pozostać ON podczas resetu MCU/bootloadera aż do `board_early_init()`. Nieusuwalne programowo — HIL-04/05 + niezależne odcięcie wody (zawór główny NC / wyłącznik 24 VAC).
2. Odczyt rejestru ekspandera ≠ stan styków; sklejony styk jest niewykrywalny bez czujnika przepływu.
3. Pinout z wiki/ESPHome/kodu producenta; brak schematu PCB (S6). W szczególności W5500 RST=GPIO39 tylko z kodu demo.
4. Kasowanie flash (historia, NVS) może opóźnić STOP o dziesiątki–setki ms (ADR-019) — pomiar HIL-16.
5. HTTP bez TLS, token Bearer w LAN — tylko zaufana sieć/VLAN lub reverse proxy z TLS. MQTT bez TLS.
6. PBKDF2 10 000 iteracji: czas logowania na ESP32-S3 niezmierzony (szacunkowo < 1 s); obciąża zadanie HTTP, nie silnik.
7. Konsola USB Serial/JTAG i brak PSRAM to założenia (ADR-016) — HIL-01.
8. Moduł Modbus może pozostać ON po utracie magistrali lub zasilania (brak watchdoga w dokumentacji, przekaźniki bistabilne w wariancie C) — ADR-022; latencja STOP z odłączonym modułem w symulatorze 400–540 ms.
9. Symulator i testowy broker: wyłącznie loopback; test MQTT z urządzeniem wymaga brokera osiągalnego w LAN — osobna decyzja użytkownika (HIL-18).

## Pytania do użytkownika (nieblokujące)
- Czy instalacja ma zawór główny NC lub wyłącznik zasilania zaworów sterowany niezależnie? (wpływa na dopuszczenie do prób z wodą)
- Jakie napięcie zaworów (24 VAC?) i czy przewidziano tłumiki RC/warystory na stykach?
- Czy MQTT ma być testowany z urządzeniem na osobnym brokerze w LAN (np. rootless podman/VM)?
- Czy potrzebna jest rola tylko-do-odczytu w panelu (P1)?

## Następne kroki
**Pierwsze zadanie następnej sesji (z płytką):** PROMPT_HARDWARE.md → HIL-01 (identyfikacja, flash ID, port USB) bez żadnych obciążeń na stykach, potem flash obrazu commissioning z `dist/0.1.0/commissioning` po świadomym zatwierdzeniu i wykonanie HIL-03…HIL-11 oraz HIL-04/05 (`reset_test`).

Bez sprzętu (kolejna sesja programistyczna):
1. Modbus na urządzeniu: transport UART RS485 (GPIO17/18) + osobne zadanie Modbus z kolejką (ADR-022), domyślnie wyłączony; dopiero potem HIL-13.
2. OTA przez lokalne WWW (tylko rozbrojony, rollback już włączony).
3. Przepływomierz (zliczanie impulsów DI) w symulatorze.
4. Kontrola nagłówka `Host` w API (ochrona przed DNS rebinding).
5. Pomiar czasu PBKDF2 i obciążenia HTTP na urządzeniu (po HIL-17).

## W toku: audyt v0.1.0 (2026-12-10, przerwane limitem sesji)
Asynchroniczny Modbus zacommitowany lokalnie (commit „Async Modbus worker…”); audyt i poprawki w toku:
- Nowy asynchroniczny Modbus: `components/gc_core/{include/gc,src}/modbus_async.*` (worker jest właścicielem magistrali; silnik nigdy na nią nie czeka; OFF przed ON; ON nigdy nie jest ponawiane bez nowego polecenia; samoczynnie włączone przekaźniki są wyłączane; tryb `outputs_locked` = wyłącznie odczyt).
- Testy: `tests/test_modbus_async.cpp` (7) — host 90/90 OK; TSan dla nowych testów bez uwag.
- Symulator `--modbus` używa workera: STOP przy odłączonym module 0–4 ms (było 400–540 ms); brak potwierdzenia wykrywany po ≤ ~2,5 s → FAULT.
- Urządzenie: `components/gc_platform/modbus_rtu.cpp` (UART RS485 + zadanie `gc_modbus`, prio 4), Kconfig `GC_MODBUS_*`, `GC_RS485_*`; domyślnie wyłączone; wyjścia Modbus twardo zablokowane (`kOutputsLocked = true`), moduł nie jest rejestrowany w SafeOutputs. Build firmware: domyślny 0xc02a0 B (75% wolne), z `CONFIG_GC_MODBUS_ENABLE=y` 0xc4ae0 B (74% wolne); oba bez ostrzeżeń w kodzie projektu.
Pozostało: zebrać raporty 6 audytorów, poprawki, ADR-023, HIL-13 (tryb monitorowania), pełna regresja `scripts/test.sh`, `scripts/build.sh --clean`, dist z nowego commitu, `AUDIT_REPORT.md`.
