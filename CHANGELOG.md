# Changelog

Format: [Keep a Changelog](https://keepachangelog.com/), wersjonowanie semantyczne. Wydania przed walidacją HIL mają status UNVERIFIED_HARDWARE.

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
