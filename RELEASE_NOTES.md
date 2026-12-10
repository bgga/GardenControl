# GardenControl 0.2.0 — informacje o wydaniu

**Status: UNVERIFIED_HARDWARE / READY_FOR_BENCH_TESTS** (2026-12-10, weryfikacja końcowa 2026-12-11, tag `v0.2.0`)

Wydanie poprawkowe po audycie v0.1.0 (`AUDIT_REPORT.md`, 96 ustaleń: 56 naprawionych, 11 częściowo, 29 otwartych/dokumentacyjnych). Obrazy dla ESP32-S3 zostały rzeczywiście zbudowane, testy hosta i symulacje awarii przechodzą. Firmware **nigdy nie działał na płytce** Waveshare ESP32-S3-ETH-8DI-8RO. Wydanie służy wyłącznie do testów stołowych bez obciążeń (docs/HARDWARE_VALIDATION.md). Nie wolno go podłączać do elektrozaworów ani instalacji wodnej.

Zmiany względem 0.1.0: `CHANGELOG.md`. Informacje o wydaniu 0.1.0: historia Git (commit `1898def`).

## Najważniejsze poprawki z audytu

- STOP anuluje polecenia startu czekające w kolejce; aktywne lub nieczytelne wejście STOP zatrzymuje pracę w trakcie podlewania.
- Każdy cykl z zaworem głównym po pierwszym nie przechodzi już w FAULT (SAFE-1).
- Zagnieżdżony JSON nie przepełnia stosu; wolny klient HTTP nie blokuje serwera (limit 10 s na całe ciało żądania).
- OFF potwierdzany odczytem zwrotnym; samoczynny reset ekspandera daje alarm.
- Modbus RTU w osobnym zadaniu FreeRTOS (silnik nigdy nie czeka na RS485), na urządzeniu tylko monitor — zapis zablokowany w kodzie, domyślnie wyłączony (ADR-023).
- RTC: czas z fabrycznego firmware odrzucany do pierwszej synchronizacji SNTP.

## Wyniki testów (rzeczywiste)

| Polecenie | Commit | Wynik |
|---|---|---|
| `scripts/test.sh` — `gc_tests` Debug / ASan+UBSan / TSan | `0a7705a` | 112/112 w każdym wariancie, brak raportów sanitizerów |
| — `node --check` web/app.js, web/i18n.js | `0a7705a` | OK |
| — symulacje awarii `tests/integration/test_fault_sim.py` | `0a7705a` | 22/22 PASS |
| — E2E MQTT `tests/integration/test_mqtt_sim.py` (amqtt 0.12.2, 127.0.0.1) | `0a7705a` | PASS |
| `scripts/build.sh --clean` | `f32efde` | oba obrazy, 0 ostrzeżeń → `dist/0.2.0` |
| kontrolny `scripts/build.sh --clean` | `0a7705a` | 10/10 plików `.bin`/`.elf` bajtowo identycznych z `dist/0.2.0` |

Commity po `f32efde` zmieniają wyłącznie dokumentację, więc obrazy odpowiadają kodowi wydania.

Niewykonane: wszystkie testy HIL-01…HIL-20 (brak płytki), test MQTT z urządzeniem, pomiary czasu na ESP32-S3.

## Artefakty

Lokalnie w `dist/0.2.0/` (katalog ignorowany przez Git; odtwarzany przez `scripts/build.sh` z commitu `f32efde` lub `v0.2.0`). Manifest: `git_commit f32efde7fde568eac384eb41cf54afbd3ef74c58`, `git_dirty false`.

| Plik | Adres | SHA256 |
|---|---|---|
| `controller/bootloader.bin` | 0x0 | `3d938819884b5384eb6f32f09baeb6f27efdcc4295a30e46719b6239503dc765` |
| `controller/partition-table.bin` | 0x8000 | `83baa075882e80ce6f0a70b4bca2e9dbf6fb3eefe3951267267338f92c55d9d3` |
| `controller/ota_data_initial.bin` | 0x29000 | `7d2c7ac4888bfd75cd5f56e8d61f69595121183afc81556c876732fd3782c62f` |
| `controller/gardencontrol-controller-0.2.0.bin` (796 912 B) | 0x30000 | `b8df57426489fb759e0138865b44ceedf51a1007ae1f141362238bf80c34dcf4` |
| `commissioning/bootloader.bin` | 0x0 | `3d938819884b5384eb6f32f09baeb6f27efdcc4295a30e46719b6239503dc765` |
| `commissioning/partition-table.bin` | 0x8000 | `83baa075882e80ce6f0a70b4bca2e9dbf6fb3eefe3951267267338f92c55d9d3` |
| `commissioning/ota_data_initial.bin` | 0x29000 | `7d2c7ac4888bfd75cd5f56e8d61f69595121183afc81556c876732fd3782c62f` |
| `commissioning/gardencontrol-commissioning-0.2.0.bin` (446 960 B) | 0x30000 | `f6980559673686386b5515bd49077e56f25d5338eaa626c081e311cb15ccc6f9` |

Ponadto: pliki `.elf`, `flasher_args.json`, `sdkconfig`, `manifest.json`, `SHA256SUMS` (12 pozycji), `FLASHING.md`, `THIRD_PARTY_NOTICES.md`. Toolchain: ESP-IDF v5.5.6 (`880a203ae603d08a94d06aa01e0d6761958e5e9e`), xtensa-esp-elf esp-14.2.0_20260121, `CONFIG_APP_REPRODUCIBLE_BUILD=y`. Obraz sterownika zajmuje 25% partycji 3 MB, commissioning 14%.

## Ryzyka (skrót — pełna lista w `AUDIT_REPORT.md`, rozdz. 7)

1. TCA9554 nie ma linii reset — przekaźnik może zostać ON podczas resetu MCU. Nieusuwalne programowo: pomiar HIL-03/04/05 i niezależne odcięcie wody.
2. Odczyt rejestru ekspandera nie potwierdza stanu styków.
3. Pinout z wiki, ESPHome i kodu demo producenta; schemat PCB niedostępny.
4. Kasowanie flash może opóźniać STOP (HIL-16); szczyty sterty oszacowane, nie zmierzone.
5. HTTP i MQTT bez TLS — tylko w zaufanej sieci.
6. Moduły Modbus mogą pozostać ON po utracie magistrali lub zasilania — zapis zablokowany do HIL-13.

## Uruchomienie symulatora

```bash
scripts/run-simulator.sh                         # http://127.0.0.1:18080/, dane w ./sim-data
scripts/run-simulator.sh --outputs 16 --modbus   # 8 lokalnych + moduł Modbus mb1 (symulowany)
ssh -L 18080:127.0.0.1:18080 <użytkownik>@<serwer>   # dostęp z innego komputera
```

Przy pierwszym starcie z pustym `sim-data/` symulator wypisuje na stdout `SETUP CODE: XXXXX-XXXXX`.

## Następna sesja (z płytką)

`PROMPT_HARDWARE.md`: HIL-01 (identyfikacja, flash ID, port USB) bez obciążeń, HIL-02 (kopia fabrycznej flash), za świadomą zgodą flash `dist/0.2.0/commissioning` według `FLASHING.md`, HIL-03…HIL-11 oraz HIL-04/05 (`reset_test … restart_raw|panic|wdt`, przycisk EN); dopiero potem obraz sterownika (HIL-12, HIL-16…HIL-20).
