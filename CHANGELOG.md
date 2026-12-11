# Changelog

Format: [Keep a Changelog](https://keepachangelog.com/), wersjonowanie semantyczne. Wydania przed walidacją HIL mają status UNVERIFIED_HARDWARE.

## [Unreleased] — 0.3.0-dev (gałąź `feature/hybrid-server`) — UNVERIFIED_HARDWARE

Architektura hybrydowa: autonomiczny sterownik + opcjonalny GardenControl Server (ADR-024…027).

### Dodano (firmware, addytywnie — rdzeń bezpieczeństwa bez zmian)
- Protokół serwer↔sterownik `proto` 1 (`docs/PROTOCOL.md`): retained `B/meta` (wersja, `boot_id`, revision, ostatni `seq`, `caps`), strumień `B/event`, `cmd_result` z `proto`/`boot_id`/`ts` i `request_id` także dla STOP, polecenie `mode` w JSON, `revision` w `B/state`, `proto`/`caps`/`boot_id` w `GET info`, `boot_id` w `GET status`.
- Tokeny API (`gct_…`, maks. 4, w NVS tylko SHA-256): `GET/POST auth/tokens`, `POST auth/tokens/{id}/revoke`; bez prawa do zarządzania hasłem, tokenami i sekretem MQTT; zmiana hasła unieważnia tokeny.
- Symulator: `--device-id` (kilka symulatorów jednocześnie).

### Dodano (serwer)
- `server/backend` (FastAPI, SQLite), `server/frontend` (React, TypeScript, Tailwind, komponenty shadcn/ui, ECharts, PWA, PL/EN), `compose.yaml`, `compose.traefik.yaml`, Mosquitto z ACL, profil symulatora, `scripts/run-server.sh`, `docs/SERVER.md`, `shared/protocol/*.schema.json`.
- Testy: pytest backendu, `tests/integration/test_server_sim.py` (E2E i awarie z dwoma symulatorami).

### Zmieniono
- CMake ponownie konfiguruje projekt po zmianie `VERSION` (wcześniej przyrostowy build zachowywał starą wersję).
- Mosquitto w compose (`mqtt`, `sim-mqtt`) działa od startu jako użytkownik `mosquitto` (uid 1883) bez capabilities; plik haseł brokera: `/mosquitto/config/passwd` (wolumen `mqttconf`).

### Naprawiono
- Serwer w obrazie Docker kończył się błędem przy starcie (wyszukiwanie `VERSION` zakładało układ repozytorium).
- Mosquitto z `cap_drop: ALL` nie startował (próba `chown` i zrzucenia uprawnień roota).

## [0.2.0] — 2026-12-10 — UNVERIFIED_HARDWARE / READY_FOR_BENCH_TESTS

Wydanie po kompleksowym audycie v0.1.0 (AUDIT_REPORT.md). Nadal bez jakiejkolwiek walidacji na fizycznym urządzeniu.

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
