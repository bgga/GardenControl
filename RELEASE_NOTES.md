# GardenControl 0.1.0 — informacje o wydaniu

**Status: UNVERIFIED_HARDWARE / READY_FOR_BENCH_TESTS** (2026-12-10)

Obrazy dla ESP32-S3 zostały rzeczywiście zbudowane, a testy hosta przechodzą. Firmware **nigdy nie działał na płytce** Waveshare ESP32-S3-ETH-8DI-8RO. To wydanie służy wyłącznie do testów stołowych bez obciążeń (docs/HARDWARE_VALIDATION.md). Nie wolno go podłączać do elektrozaworów ani instalacji wodnej.

## Co działa (i jak to sprawdzono)

| Funkcja | Sprawdzone przez |
|---|---|
| Silnik nawadniania: tryby, STOP ALL, zatrzask awarii, kolejka, jedna sekcja naraz, break-before-make, twarde limity czasu, zawór główny | 83 testy hosta (zwykłe, ASan+UBSan, TSan) |
| Harmonogram: dni tygodnia, wiele godzin, korekta %, Europe/Warsaw z DST, brak nadrabiania, odporność na skoki czasu i restart | testy hosta |
| Konfiguracja: walidacja, rewizje, zapis A/B z CRC, eksport/import bez sekretów, reset | testy hosta, symulator |
| Bezpieczeństwo dostępu: kod setup z konsoli, PBKDF2, tokeny Bearer, backoff logowania, rate limit, CSP | testy hosta, symulator |
| Panel WWW PL/EN (telefon i desktop) | symulator (Playwright), osadzony w obrazie |
| MQTT + Home Assistant Discovery, LWT, odrzucanie retained/DUP/przeterminowanych poleceń | testy hosta + test E2E z izolowanym brokerem amqtt |
| Trwała historia zdarzeń (odporna na zanik zasilania) | testy hosta (zerwany zapis, przerwane kasowanie), restart symulatora |
| Wejścia: NO/NC, debounce, czujnik deszczu, przycisk STOP | testy hosta |
| Modbus RTU + sterownik Waveshare Modbus RTU Relay (V3) | testy hosta (ramki z dokumentacji producenta), symulator `--modbus` |
| Sterowniki płytki (TCA9554, DI, PCF85063, W5500), SNTP, HTTP, esp-mqtt, NVS, rollback, TWDT | **tylko kompilacja** |
| Obraz commissioning (REPL, `relay_pulse`, `reset_test`, `i2c_scan`, `di`, `rtc`, `eth`) | **tylko kompilacja** |

## Co jest wyłącznie symulowane lub niezaimplementowane

- Symulowane (tylko w symulatorze): wyjścia, wejścia, moduły Modbus, czas („podróże w czasie”), restart. Symulator jest jednoznacznie oznaczony (baner, `hw_status: SIMULATOR`) i działa tylko na 127.0.0.1.
- Na urządzeniu niepodłączone: Modbus (brak transportu RS485 i asynchronicznego workera — ADR-022).
- Niezaimplementowane: przepływomierz, ciśnienie, microSD, OTA przez WWW, Wi-Fi, mDNS, TLS, role użytkowników.

## Wyniki testów (rzeczywiste, commit `ecb88fcc9a35f0e89629546eb496450c8aafb569`)

| Polecenie | Wynik |
|---|---|
| `scripts/test.sh` — gc_tests (Debug) | 83 przypadki, 0 błędów |
| — gc_tests ASan + UBSan | 83 przypadki, 0 błędów, brak raportów sanitizera |
| — gc_tests TSan | 83 przypadki, 0 błędów, brak raportów TSan |
| — `node --check` web/app.js, web/i18n.js | OK |
| — `tests/integration/test_mqtt_sim.py` (amqtt 0.12.2, 127.0.0.1) | PASS, 20/20 asercji |
| `scripts/build.sh --clean` ×2 | oba obrazy zbudowane; pliki `.bin` identyczne bit w bit w obu przebiegach |
| Pomiar w symulatorze: latencja STOP przy odłączonym module Modbus | 400–540 ms (cel 250 ms dotyczy wyjść lokalnych) |

Niewykonane: wszystkie testy HIL-01…HIL-20 (brak płytki), test MQTT z urządzeniem, pomiary czasu na ESP32-S3.

## Artefakty

Lokalnie w `dist/0.1.0/` (katalog ignorowany przez Git; odtwarzany przez `scripts/build.sh`):

| Plik | Adres | Rozmiar | SHA256 |
|---|---|---|---|
| `controller/bootloader.bin` | 0x0 | 20 512 | `3d938819884b5384eb6f32f09baeb6f27efdcc4295a30e46719b6239503dc765` |
| `controller/partition-table.bin` | 0x8000 | 3 072 | `83baa075882e80ce6f0a70b4bca2e9dbf6fb3eefe3951267267338f92c55d9d3` |
| `controller/ota_data_initial.bin` | 0x29000 | 8 192 | `7d2c7ac4888bfd75cd5f56e8d61f69595121183afc81556c876732fd3782c62f` |
| `controller/gardencontrol-controller-0.1.0.bin` | 0x30000 | 781 712 | `425872ed2023f2cd9cfe13713dfd6855df5c8b36b8ca72166c889321a6eb5c0d` |
| `commissioning/bootloader.bin` | 0x0 | 20 512 | `3d938819884b5384eb6f32f09baeb6f27efdcc4295a30e46719b6239503dc765` |
| `commissioning/partition-table.bin` | 0x8000 | 3 072 | `83baa075882e80ce6f0a70b4bca2e9dbf6fb3eefe3951267267338f92c55d9d3` |
| `commissioning/ota_data_initial.bin` | 0x29000 | 8 192 | `7d2c7ac4888bfd75cd5f56e8d61f69595121183afc81556c876732fd3782c62f` |
| `commissioning/gardencontrol-commissioning-0.1.0.bin` | 0x30000 | 446 288 | `ed8c29039c7bf99ce019edabeea2ebb44e60978925e6921a56a4bc66a44c1249` |

Ponadto: pliki `.elf`, `flasher_args.json`, `sdkconfig`, `manifest.json` (adresy z `flasher_args.json`, ustawienia flash DIO 80 MHz 16 MB, wersja toolchainu), `SHA256SUMS`, `FLASHING.md`. Toolchain: ESP-IDF v5.5.6 (`880a203ae603d08a94d06aa01e0d6761958e5e9e`), xtensa-esp-elf esp-14.2.0_20260121. Obraz sterownika zajmuje 25% partycji 3 MB, commissioning 15%, DIRAM statycznie 22%.

## Ryzyka (skrót — pełna lista w docs/STATUS.md)

1. TCA9554 nie ma linii reset, więc przekaźnik może zostać ON podczas resetu MCU. Tego nie da się usunąć programowo. Wymagane są pomiar HIL-04/05 i niezależne odcięcie wody.
2. Odczyt rejestru ekspandera nie potwierdza stanu styków.
3. Pinout pochodzi z wiki, ESPHome i kodu demo producenta; schemat PCB jest niedostępny.
4. Kasowanie flash może opóźniać STOP (HIL-16).
5. HTTP i MQTT działają bez TLS — tylko w zaufanej sieci.
6. Moduły Modbus mogą pozostać ON po utracie magistrali lub zasilania.

## Uruchomienie symulatora

```bash
scripts/run-simulator.sh                         # http://127.0.0.1:18080/, dane w ./sim-data
scripts/run-simulator.sh --outputs 16 --modbus   # 8 lokalnych + moduł Modbus mb1 (symulowany)
ssh -L 18080:127.0.0.1:18080 <użytkownik>@<serwer>   # dostęp z innego komputera
```

Przy pierwszym starcie z pustym `sim-data/` symulator wypisuje na stdout `SETUP CODE: XXXXX-XXXXX`. W panelu podaj ten kod i ustaw hasło administratora.

## Następna sesja (z płytką)

Użyj `PROMPT_HARDWARE.md`. Kolejność:

1. HIL-01: identyfikacja płytki, flash ID, port USB — bez obciążeń na stykach.
2. Za świadomą zgodą: flash obrazu `dist/0.1.0/commissioning` według `FLASHING.md`.
3. HIL-03…HIL-11 oraz HIL-04/05 (`reset_test`).
4. Dopiero potem obraz sterownika: HIL-12, HIL-16…HIL-20.

Czynności wymagające sprzętu wylicza checklista w docs/HARDWARE_VALIDATION.md.
