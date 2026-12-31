# Architektura firmware sterownika

Opis wewnętrznej architektury firmware: moduły, model danych, maszyna stanów i kontrakty. Dokument powstał jako
specyfikacja przed implementacją; implementacja go realizuje, a odstępstwa opisują decyzje w
[DECISIONS.md](DECISIONS.md). Całość systemu (sterownik + opcjonalny serwer): [HYBRID_ARCHITECTURE.md](HYBRID_ARCHITECTURE.md),
protokół [PROTOCOL.md](PROTOCOL.md), serwer [SERVER.md](SERVER.md).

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
  EVENTS --> SIGNALS[Status LED + buzzer, read-only]
  RS485[RS485 manager, read-only] --> UI
```

Sygnalizacja (ADR-030) jest konsumentem migawek i zdarzeń, tak jak UI i MQTT: osobne zadanie o priorytecie 2 (engine 16, sieć/MQTT wyżej, zadanie serwisowe 3), bez wpływu na silnik. Logika `gc::SignalPlanner`/`gc::SignalRunner` jest wspólna dla firmware, symulatora i testów.
Wyświetlacz (od 0.6.0, ADR-061): `gc::DisplayRunner` w zadaniu `gc_display` (priorytet 1) co 250 ms czyta migawkę, dziennik zdarzeń, czujniki i stan sieci, rysuje obraz w RAM (`display_screens.cpp`) i wysyła zmienione strony przez `gc::IDisplayPanel`. Sterownik układu (`gcp::OledPanel`) ma własną magistralę I2C, otwieraną dopiero po włączeniu. Ten sam kod rysuje podgląd w panelu i symulatorze.
RS485 (od 0.6.0, ADR-052): `gc::Rs485Manager` w osobnym zadaniu `gc_rs485` (priorytet 4) jest jedynym użytkownikiem magistrali i odczytuje moduły; jedyny zapis to nadanie modułowi wolnego adresu na żądanie (ADR-056). Wyniki trafiają do REST i panelu; silnik z nich nie korzysta i na nie nie czeka. Czujniki (ADR-054): `gc::read_sensor` przelicza ostatni odczyt modułu dopiero przy zapytaniu, bez własnego stanu. Od ADR-057 przeliczanie jest jedno dla wszystkich wielkości (`gc::scale_current`, profile w `sensor_profiles.cpp`), a to, co wymaga pamięci (wygładzanie, alarmy), trzyma `gc::SensorMonitor`. Wywołuje go zadanie `gc_rs485` po każdym obiegu i działa raz na nową próbkę; alarmy wysyła do silnika kolejką poleceń jako ostrzeżenia. REST i mostek MQTT tylko czytają jego stan.
Przepływomierz (od 0.7.0, ADR-063): impulsy liczy układ PCNT (`gcp::PulseCounter` za `gc::IPulseCounter`), a `gc::FlowMeter::step` w zadaniu serwisowym co 500 ms odczytuje licznik i liczy Hz, l/min oraz litry. Spóźniony odczyt wydłuża tylko okno pomiaru, impulsy nie giną. Silnik z wyniku nie korzysta, a `InputProcessor` traktuje to wejście jak wyłączone (`switch_inputs`).
Tylko jedno zadanie/aktor silnika ma prawo zmieniać stan nawadniania. STOP ma osobny priorytetowy mechanizm, nie może zginąć przy pełnej kolejce. Oddzielić czas monotoniczny od zegara kalendarzowego. Nie blokować pętli bezpieczeństwa podczas zapisu Flash/SD, DNS, HTTP czy Modbus; ograniczyć timeouty. HAL ma zwracać wynik i stan known/unknown; odczyt rejestru nie oznacza potwierdzenia fizycznych styków. Snapshoty bez wyścigów, ograniczone kolejki i rozmiary payloadów. NVS zapis poza krytyczną ścieżką. Restart przy watchdog nie może sam uzbrajać systemu.

## Model danych (propozycja)
- `Config(schema_version, device_id, timezone, network, mqtt, limits, io_map, sensors, zones, programs)`; walidacja atomowa i wersja/revision do kontroli konfliktów edycji.
- `OutputRef(driver_id, channel)`; `driver_id=local` albo jawny identyfikator Modbus; bez duplikatów także master/pump. Wyjście niedostępne nie może być uzbrojone.
- `Zone(id, name, type, output_ref, enabled, default_seconds, max_seconds, adjust_pct, expected_flow?)`.
- `Program(id, name, enabled, ordered_steps[{zone_id, duration_s}], day_rule, weekdays, interval, season, start_times, priority)` (ADR-047).
- `Run(id, origin, program_id?, zone_id, start_monotonic, deadline_monotonic, status, reason)`; kalendarz tylko dla historii/scheduler.
- `Alarm(id, severity, code, timestamp?, latched, acknowledged)`.
- `SensorValue(value?, unit, valid, age, source)`; brak pomiaru to null/unknown, nie zero.
- `ScheduleOccurrence(program_id, local_date, slot_id)` z trwałą deduplikacją; obsłużyć powtórzoną godzinę jesienią i brakującą wiosną (domyślnie pomiń nieistniejący termin, bez catch-up).

## Maszyna stanów
![Fazy: idle, preopen, watering, gap, postclose i soak](images/how/phases.svg)

BOOT_SAFE → DISARMED → IDLE (po uzbrojeniu) → PREOPEN (opcjonalny master) → WATERING → POSTCLOSE / GAP → IDLE lub następna sekcja. Od 0.5.0 (Cycle & Soak, ADR-042): gdy żaden cykl przebiegu nie może jeszcze ruszyć, POSTCLOSE → SOAK (wszystko zamknięte, koniec okresu pracy) → IDLE po upływie wsiąkania; szybki test serwisowy (ADR-041) przechodzi GAP bez przerwy. Liczniki eksploatacyjne (ADR-043): `SafeOutputs` zgłasza każde wejście i wyjście z ON obserwatorowi w wątku silnika; rekord `op_counters` zapisuje zadanie serwisowe najwyżej raz na minutę, jak `pl_state`. Każdy stan może przejść do STOPPING i DISARMED albo FAULT_LATCHED. Błąd krytyczny: przerwij plan/kolejkę, odetnij wodę, rejestruj unknown gdy brak potwierdzenia. Uznanie alarmu i uzbrojenie to odrębne operacje. Po zaniku zasilania opcjonalnie DISARMED → tryb sprzed resetu i dokończenie przerwanego przebiegu (ADR-040): silnik eksportuje rekord stanu, zadanie serwisowe zapisuje go w NVS (`pl_state`), przy starcie platforma oddaje go sterownikowi przed `boot()`. OTA tylko z bezpiecznego stanu rozbrojonego. Pauza P1 oznacza zamknięte zawory i kontrolowany restart kroku.

## REST/MQTT — kontrakt do udokumentowania w docs/API.md i docs/MQTT.md
- `GET /api/v1/status`, `/zones`, `/programs`, `/alarms`, `/history`, `/diagnostics`.
- `PUT /api/v1/config` z kontrolą revision; walidacja i blokada zmiany mapowania w trakcie pracy.
- `POST /api/v1/zones/{id}/start` z ograniczonym duration_s; `POST /programs/{id}/start`, `/stop`, `/arm`, `/disarm`, `/alarms/{id}/ack` pod `/api/v1`.
- Mutacje wymagają uwierzytelnienia i odpowiednich uprawnień, limity rozmiaru/częstotliwości, poprawne kody odpowiedzi; status nie może deklarować fizycznego potwierdzenia, jeśli go brak. Wymagać identyfikatora żądania dla deduplikacji, szczególnie MQTT QoS1.
- MQTT namespace np. `gardencontrol/<device_id>/state`, `.../availability`, `.../command`; Discovery pod `homeassistant/.../config`. Publikuj retained discovery i uzasadnione stany, nigdy retained start; odrzuć powtórzone/stare polecenia, odrzuć start na reconnect; nie wykonuj surowych poleceń relay on. HA button start/stop i number duration zamiast nieograniczonego switch ON. LWT offline, birth online dopiero po gotowości sterownika. Nie używaj prawdziwego brokera w testach.

## Układ repozytorium
```
components/gc_core/        przenośny rdzeń C++ (silnik, harmonogramy, bezpieczeństwo, API, MQTT, konfiguracja) + fake HAL
components/gc_platform/    ESP32-S3: płytka Waveshare, sterowniki, Ethernet, sieć, obraz commissioning
main/                      punkt wejścia aplikacji ESP-IDF
web/                       lokalny panel WWW sterownika (wbudowany w obraz)
simulator/                 SYMULATOR na hoście (ten sam rdzeń, fałszywy sprzęt)
host/, tests/              build hosta (CMake) i testy jednostkowe/integracyjne
server/                    GardenControl Server: backend (FastAPI), frontend (React), Dockerfile, konfiguracja wdrożenia
shared/protocol/           schematy JSON protokołu serwer ↔ sterownik
installer/                 strona instalatora ESP Web Tools (GitHub Pages)
scripts/, tools/           build, testy, analiza, pakowanie wydań; przypięte narzędzia
.github/                   GitHub Actions (CI/CD)
docs/                      dokumentacja (indeks: docs/README.md)
```
Firmware pozostaje w katalogu głównym (ESP-IDF) — ADR-026.

Dobierz układ partycji na podstawie rzeczywistej kompilacji, 16 MB i marginesu rozwoju: NVS, otadata, phy/init wg potrzeb, dwie aplikacje OTA, przestrzeń WWW/storage. Nie przyjmuj rozmiarów ani offsetów bez kontroli narzędziem ESP-IDF. Artefakty release generuj z rzeczywistego builda. Własny kod rdzenia musi kompilować się na hoście bez zależności od ESP-IDF.
