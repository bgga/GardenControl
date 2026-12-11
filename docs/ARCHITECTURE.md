# Architektura proponowana (do zatwierdzenia technicznego w repozytorium)

> Od 2026-12-11 architektura docelowa jest hybrydowa (sterownik + opcjonalny GardenControl Server): `docs/HYBRID_ARCHITECTURE.md`, protokół `docs/PROTOCOL.md`, serwer `docs/SERVER.md`. Poniższy opis firmware pozostaje aktualny.

## Stack
ESP-IDF (stabilna, przypięta wersja zgodna z komponentami); C++ dla przenośnego rdzenia, C/C++ dla adapterów ESP; FreeRTOS; NVS, LittleFS lub osadzone statyczne zasoby WWW, opcjonalne microSD; esp_http_server, MQTT, JSON, REST i SSE/WebSocket (wybór z uzasadnieniem). Prosty HTML/CSS/JS bez CDN, opcjonalny lekki build frontendu. Testy hosta CMake/CTest lub równoważne; Docker/rootless lub dedykowany toolchain. Wersje i licencje zależności przypięte, żadnych sekretów w repo.

## Granice modułów
```mermaid
flowchart TD
  UI[Local WWW / REST] --> CMD[Validated command queue]
  MQTT[MQTT / HA] --> CMD
  DI[Physical inputs] --> CMD
  SCHED[Scheduler / RTC] --> CMD
  CMD --> ENGINE[Single-owner irrigation engine]
  SENSORS[Sensor adapters] --> ENGINE
  ENGINE --> SAFE[Safety policy / interlocks]
  SAFE --> HAL[Output HAL]
  HAL --> LOCAL[TCA9554 local relays]
  HAL --> MODBUS[Optional Modbus relay driver]
  ENGINE --> EVENTS[State snapshots / events]
  EVENTS --> UI
  EVENTS --> MQTT
  EVENTS --> STORE[Async storage / history]
```
Tylko jedno zadanie/aktor silnika ma prawo zmieniać stan nawadniania. STOP ma osobny priorytetowy mechanizm, nie może zginąć przy pełnej kolejce. Oddzielić czas monotoniczny od zegara kalendarzowego. Nie blokować pętli bezpieczeństwa podczas zapisu Flash/SD, DNS, HTTP czy Modbus; ograniczyć timeouty. HAL ma zwracać wynik i stan known/unknown; odczyt rejestru nie oznacza potwierdzenia fizycznych styków. Snapshoty bez wyścigów, ograniczone kolejki i rozmiary payloadów. NVS zapis poza krytyczną ścieżką. Restart przy watchdog nie może sam uzbrajać systemu.

## Model danych (propozycja)
- `Config(schema_version, device_id, timezone, network, mqtt, limits, io_map, sensors, zones, programs)`; walidacja atomowa i wersja/revision do kontroli konfliktów edycji.
- `OutputRef(driver_id, channel)`; `driver_id=local` albo jawny identyfikator Modbus; bez duplikatów także master/pump. Wyjście niedostępne nie może być uzbrojone.
- `Zone(id, name, type, output_ref, enabled, default_seconds, max_seconds, expected_flow?)`.
- `Program(id, name, enabled, ordered_steps[{zone_id, duration_s}], weekdays, start_times, priority)`.
- `Run(id, origin, program_id?, zone_id, start_monotonic, deadline_monotonic, status, reason)`; kalendarz tylko dla historii/scheduler.
- `Alarm(id, severity, code, timestamp?, latched, acknowledged)`.
- `SensorValue(value?, unit, valid, age, source)`; brak pomiaru to null/unknown, nie zero.
- `ScheduleOccurrence(program_id, local_date, slot_id)` z trwałą deduplikacją; obsłużyć powtórzoną godzinę jesienią i brakującą wiosną (domyślnie pomiń nieistniejący termin, bez catch-up).

## Maszyna stanów
BOOT_SAFE → DISARMED → IDLE (po uzbrojeniu) → PREOPEN (opcjonalny master) → WATERING → POSTCLOSE / GAP → IDLE lub następna sekcja. Każdy stan może przejść do STOPPING i DISARMED albo FAULT_LATCHED. Błąd krytyczny: przerwij plan/kolejkę, odetnij wodę, rejestruj unknown gdy brak potwierdzenia. Uznanie alarmu i uzbrojenie to odrębne operacje. OTA tylko z bezpiecznego stanu rozbrojonego. Pauza P1 oznacza zamknięte zawory i kontrolowany restart kroku.

## REST/MQTT — kontrakt do udokumentowania w docs/API.md i docs/MQTT.md
- `GET /api/v1/status`, `/zones`, `/programs`, `/alarms`, `/history`, `/diagnostics`.
- `PUT /api/v1/config` z kontrolą revision; walidacja i blokada zmiany mapowania w trakcie pracy.
- `POST /api/v1/zones/{id}/start` z ograniczonym duration_s; `POST /programs/{id}/start`, `/stop`, `/arm`, `/disarm`, `/alarms/{id}/ack` pod `/api/v1`.
- Mutacje wymagają uwierzytelnienia i odpowiednich uprawnień, limity rozmiaru/częstotliwości, poprawne kody odpowiedzi; status nie może deklarować fizycznego potwierdzenia, jeśli go brak. Wymagać identyfikatora żądania dla deduplikacji, szczególnie MQTT QoS1.
- MQTT namespace np. `gardencontrol/<device_id>/state`, `.../availability`, `.../command`; Discovery pod `homeassistant/.../config`. Publikuj retained discovery i uzasadnione stany, nigdy retained start; odrzuć powtórzone/stare polecenia, odrzuć start na reconnect; nie wykonuj surowych poleceń relay on. HA button start/stop i number duration zamiast nieograniczonego switch ON. LWT offline, birth online dopiero po gotowości sterownika. Nie używaj prawdziwego brokera w testach.

## Repozytorium po implementacji
```
CLAUDE.md
README.md
CHANGELOG.md
PROMPT_START.md
PROMPT_HARDWARE.md
CMakeLists.txt
sdkconfig.defaults
partitions.csv
Dockerfile / compose.yaml (jeżeli potrzebne)
main/
components/core/       # scheduler, engine, safety, model
components/hal/        # interfaces, fake, waveshare
components/network/    # ethernet, time, mqtt, HTTP
components/storage/
boards/waveshare_8di_8ro/
web/
simulator/
tests/
scripts/
docs/
.github/workflows/     # opcjonalnie
```
Dobierz układ partycji na podstawie rzeczywistej kompilacji, 16 MB i marginesu rozwoju: NVS, otadata, phy/init wg potrzeb, dwie aplikacje OTA, przestrzeń WWW/storage. Nie przyjmuj rozmiarów ani offsetów bez kontroli narzędziem ESP-IDF. Artefakty release generuj z rzeczywistego builda. Własny kod rdzenia musi kompilować się na hoście bez zależności od ESP-IDF.
