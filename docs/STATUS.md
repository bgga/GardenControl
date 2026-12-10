# Status projektu GardenControl

Ostatnia aktualizacja: 2026-12-10 (sesja 2: audyt v0.1.0 i wydanie 0.2.0, nadal przed dostawą płytki)
Status wydania **0.2.0**: **UNVERIFIED_HARDWARE / READY_FOR_BENCH_TESTS** — oba obrazy ESP32-S3 zbudowane z commitu `f32efde`, testy hosta i symulacje awarii zaliczone; **żaden** element nie był uruchomiony na fizycznej płytce. To nie jest wydanie produkcyjne. Nie podłączać elektrozaworów przed przejściem bramki HIL (docs/HARDWARE_VALIDATION.md). Wyniki audytu: `AUDIT_REPORT.md`.

## Fazy sesji 1
| Faza | Zakres | Stan |
|---|---|---|
| 0 | Audyt źródeł, profil sprzętu, toolchain, ADR | ukończona |
| 1 | Rdzeń: model, walidacja, silnik, SafeOutputs, scheduler, TZ, fake HAL, testy | ukończona |
| 2 | Adapter Waveshare (TCA9554, DI, PCF85063, W5500, NVS), build esp32s3, commissioning | ukończona (bez HIL) |
| 3 | API/auth/konfiguracja, WWW, MQTT/HA, sieć na urządzeniu | ukończona (urządzenie: tylko kompilacja) |
| 4 | Symulator, testy E2E, artefakty `dist/`, skrypty, dokumentacja | ukończona |
| 5 | P1: trwała historia, deszcz, wejście STOP, Modbus RTU (rdzeń + symulator) | ukończone; przepływ, SD, OTA — nie rozpoczęte |

## Sesja 2 — audyt v0.1.0 → 0.2.0
| Krok | Stan |
|---|---|
| Audyt przez 6 niezależnych subagentów (architektura/licencje; bezpieczeństwo nawadniania, restarty, zasilanie; pamięć i współbieżność; API/WWW/MQTT i wydajność WWW; harmonogramy; sprzęt Waveshare i RS485) | ukończony — 95 ustaleń + 1 z symulacji awarii, `AUDIT_REPORT.md` |
| Nieblokujący Modbus w osobnym zadaniu FreeRTOS, wyjścia zewnętrzne zablokowane | ukończony (ADR-023), na urządzeniu domyślnie wyłączony, tylko kompilacja |
| Poprawki ustaleń Wysokich i Średnich | ukończone poza: HW-1 (sprzętowe), LIC-1 (decyzja właściciela), częściowo MEM-2, API-3, RS485-4/5/6 |
| Rozszerzona regresja + symulacje awarii | ukończone (rozdz. „Wyniki testów”) |
| Czysty build, `dist/0.2.0`, weryfikacja zgodności z końcowym commitem | ukończone |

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
| Modbus RTU master + sterownik Waveshare Modbus RTU Relay (V3) | host-tested, symulator (`--modbus`) | `test_modbus.cpp` |
| Asynchroniczny Modbus (`ModbusWorker`, zadanie `gc_modbus`, transport UART RS485) | host-tested (także TSan), symulator, compiled (`CONFIG_GC_MODBUS_ENABLE=y`); **na urządzeniu tylko monitor, zapis zablokowany, domyślnie wyłączony** (ADR-023) | `test_modbus_async.cpp`, `tests/integration/test_fault_sim.py` |
| Przepływomierz, ciśnienie, microSD, OTA przez WWW, Wi-Fi, mDNS, TLS, role | not implemented | — |

## Wyniki testów — 0.2.0 (2026-12-10, rzeczywiste przebiegi)
Szczegóły i tabele: `AUDIT_REPORT.md`, rozdz. 5–6.
- `scripts/test.sh` na `c9053cc`: `gc_tests` **111/111** w trzech wariantach (Debug, ASan+UBSan, TSan), `node --check` OK, E2E MQTT **PASS**. Po dodaniu testu FSIM-1 (`87ffc1a`, `493ea46`): **112/112** (Debug).
- Symulacje awarii `tests/integration/test_fault_sim.py` (`87ffc1a`): **22/22 PASS** — moduł RS485 offline w trakcie podlewania (STOP 0–1 ms, wyjście zdalne UNKNOWN, FAULT, po powrocie magistrali OFF), błędy CRC (start odrzucony `output_unavailable`, zawór główny zamknięty), moduł bez przełączenia (FAULT), awaria odczytu I2C w trakcie podlewania (FAULT ≈ 3 s), restart w trakcie podlewania (rozbrojony, wyjścia OFF).
- Panel WWW w symulatorze (Playwright): 1 timer po 6 przełączeniach kart, maks. 1 żądanie w locie, odpytywanie 1 s / 3 s, stabilny przycisk STOP.
- Build `scripts/build.sh --clean` na `f32efde`: sterownik 0xc28f0 B (75% wolne), commissioning 0x6d1f0 B (86% wolne), wariant Modbus 0xc72e0 B (74% wolne); 0 ostrzeżeń; `dist/0.2.0` — `sha256sum -c` 12/12 OK, manifest `git_commit f32efde`, `git_dirty false`.

Wyniki wydania 0.1.0 (commit `ecb88fc`, 83 testy): RELEASE_NOTES.md w historii Git (commit `1898def`).

## Polecenia
```bash
scripts/setup-toolchain.sh        # jednorazowo: ESP-IDF v5.5.6 do .toolchain/ (bez sudo)
python3 -m venv .venv && .venv/bin/pip install cmake==3.31.6 ninja==1.11.1.4   # narzędzia hosta
scripts/test.sh [--quick]         # testy hosta (+ASan/UBSan, TSan, JS, symulacje awarii, MQTT E2E)
scripts/build.sh [--clean]        # oba obrazy + dist/<wersja>/ (nie flashuje)
scripts/run-simulator.sh          # symulator: http://127.0.0.1:18080/ (dane: ./sim-data)
scripts/run-simulator.sh --outputs 16 --modbus   # + symulowany moduł Modbus mb1
scripts/mqtt-test-broker.sh       # testowy broker 127.0.0.1:18883
```
Dostęp do symulatora z innego komputera: `ssh -L 18080:127.0.0.1:18080 <użytkownik>@<serwer>`, potem http://127.0.0.1:18080/. Kod setup wypisuje symulator na stdout przy pierwszym starcie (pusty `sim-data/`).

## Artefakty
`dist/0.2.0/` (lokalnie, ignorowane przez Git): `controller/` i `commissioning/` (bootloader, partition-table, ota_data_initial, aplikacja `.bin` + `.elf`, `flasher_args.json`, `sdkconfig`), `manifest.json` (adresy z `flasher_args.json`, SHA256, rozmiary, wersja toolchainu, commit), `SHA256SUMS`, `FLASHING.md`, `THIRD_PARTY_NOTICES.md`. Weryfikacja: `cd dist/0.2.0 && sha256sum -c SHA256SUMS`.

## Środowisko (sprawdzone 2026-12-10)
- Debian 13 x86_64, gcc/g++ 14.2.0, Python 3.13.5, Node 24 (tylko `node --check`), ASan/UBSan/TSan.
- `.venv`: cmake 3.31.6, ninja 1.11.1.4. `.venv-mqtt`: amqtt 0.12.2 (lock: `tools/mqtt-test/requirements.lock`).
- ESP-IDF v5.5.6 (`880a203a…`) w `.toolchain/esp-idf`, xtensa-esp-elf esp-14.2.0_20260121 w `.toolchain/espressif`.
- Docker rootful dostępny, **nieużywany** (ADR-015). Port 8080 zajęty na hoście → symulator 18080.

## Ryzyka i ograniczenia (otwarte)
Pełna lista z priorytetami: `AUDIT_REPORT.md`, rozdz. 7. Najważniejsze:
1. **TCA9554 nie ma linii reset (HW-1)**: przekaźnik może pozostać ON podczas resetu MCU/bootloadera (przy panic/WDT także na czas zapisu core dump) aż do `board_early_init()`. Nieusuwalne programowo — HIL-03/04/05 (`restart_raw`, EN, panic, wdt) + niezależne odcięcie wody (zawór główny NC / wyłącznik 24 VAC).
2. Odczyt rejestru ekspandera ≠ stan styków; sklejony styk jest niewykrywalny bez czujnika przepływu.
3. Pinout z wiki/ESPHome/kodu producenta; brak schematu PCB (S6). W5500 RST=GPIO39 tylko z kodu demo.
4. Kasowanie flash (historia, NVS) może opóźnić STOP — pomiar HIL-16; priorytet silnika 16 do potwierdzenia pomiarem (HIL-12).
5. Szczyty sterty przy maksymalnych żądaniach oszacowane, nie zmierzone (MEM-2) — `alloc_failures` i `heap_min_free` w HIL.
6. HTTP i MQTT bez TLS — tylko zaufana sieć/VLAN; host w LAN może wywołać backoff logowania (API-3).
7. Modbus: przekaźniki modułu mogą pozostać ON po utracie magistrali lub zasilania (brak watchdoga, bistabilne w wariancie C). Zapis zablokowany w kodzie; odblokowanie dopiero po HIL-13 (echo, adres 0x4000, timeouty, odpięcie A/B) i nowym ADR.
8. RTC: CAP_SEL 12,5 pF przyjęty bez schematu (HIL-11); czas ustawiony fabrycznym firmware jest odrzucany do pierwszej synchronizacji SNTP.
9. ESP-IDF: `condition_variable::wait_for` liczy czas zegarem ściennym (RACE-3) — mało prawdopodobne wydłużenie oczekiwania silnika przy skoku SNTP wstecz.
10. Symulator i testowy broker: wyłącznie loopback; test MQTT z urządzeniem wymaga brokera osiągalnego w LAN — osobna decyzja użytkownika (HIL-18).

## Pytania do użytkownika (nieblokujące)
- Czy instalacja ma zawór główny NC lub wyłącznik zasilania zaworów sterowany niezależnie? (wpływa na dopuszczenie do prób z wodą)
- Jakie napięcie zaworów (24 VAC?) i czy przewidziano tłumiki RC/warystory na stykach?
- Czy MQTT ma być testowany z urządzeniem na osobnym brokerze w LAN (np. rootless podman/VM)?
- Czy potrzebna jest rola tylko-do-odczytu w panelu (P1)?
- Licencja projektu (LIC-1): pod jaką licencją udostępniać własny kod GardenControl (np. MIT/Apache-2.0) albo czy pozostaje on prywatny? Do decyzji brak pliku LICENSE i nagłówków SPDX.

## Następne kroki
**Pierwsze zadanie następnej sesji (z płytką):** PROMPT_HARDWARE.md → HIL-01 (identyfikacja, flash ID, port USB) bez żadnych obciążeń na stykach, HIL-02 (kopia fabrycznej flash), jednorazowe `erase_region` NVS, potem flash obrazu commissioning z `dist/0.2.0/commissioning` po świadomym zatwierdzeniu i wykonanie HIL-03…HIL-11 oraz HIL-04/05 (`reset_test … restart_raw|panic|wdt`, przycisk EN).

Bez sprzętu (kolejna sesja programistyczna):
1. Otwarte ustalenia niskie z `AUDIT_REPORT.md` (SCHED-4 log pominiętych startów, ARCH-11 discovery, PERF-6 ETag, PERF-7 PBKDF2, MEM-5/6/7, RACE-3 prymitywy FreeRTOS w rdzeniu).
2. OTA przez lokalne WWW (tylko rozbrojony, rollback z kontrolą zdrowia już jest).
3. Przepływomierz (zliczanie impulsów DI) w symulatorze.
4. Pomiar czasu PBKDF2 i obciążenia HTTP na urządzeniu (po HIL-17).

## W toku: domknięcie wydania 0.2.0 (przerwa 2026-12-10, czekamy na nowe okno czasowe)
Zrobione: audyt (6 subagentów), poprawki (commity `5f3ea4a`…`f32efde`), dokumentacja (ADR-023, API, MQTT, SAFETY, HIL, TESTING, CHANGELOG), symulacje awarii, czysty build i `dist/0.2.0`, wypchnięcie do `origin` (https://github.com/bgga/GardenControl, gałąź `master`). `AUDIT_REPORT.md` jest w wersji roboczej (ustalenia, poprawki i ryzyka kompletne).
Pozostało (bez zmian w kodzie, o ile testy przejdą):
1. `scripts/test.sh` na `HEAD` (pierwszy przebieg z symulacjami awarii włączonymi do skryptu).
2. Kontrolna przebudowa (`scripts/build.sh --clean` do osobnego katalogu lub ponownie) i porównanie bajtowe `.bin` z `dist/0.2.0` (build odtwarzalny).
3. RELEASE_NOTES.md dla 0.2.0 (artefakty, SHA-256, wyniki), linia statusu w README.md, usunięcie oznaczenia „WERSJA ROBOCZA” z `AUDIT_REPORT.md`.
4. Commit i push (`git push origin master`).

