# Decyzje architektoniczne (ADR)

Format: kontekst → decyzja → konsekwencje. Decyzje są odwracalne, o ile nie zaznaczono inaczej.

## ADR-001 — Własny firmware ESP-IDF, bez Arduino/ESPHome
- Kontekst: wymagania bezpieczeństwa (jeden właściciel stanu, deadline monotoniczny, kontrola inicjalizacji ekspandera) wymagają pełnej kontroli kolejności startu i zadań.
- Decyzja: natywny ESP-IDF, C++17 w rdzeniu, adaptery ESP w C++. ESPHome i kod Waveshare służą wyłącznie jako źródła referencyjne.
- Konsekwencje: więcej kodu własnego, ale jeden rdzeń testowalny na hoście.

## ADR-002 — ESP-IDF v5.5.6, lokalna instalacja w `.toolchain/`
- Kontekst: brak cmake/ESP-IDF na serwerze; Docker dostępny tylko w trybie rootful (grupa `docker`), na hoście działają produkcyjne kontenery użytkownika. CLAUDE.md preferuje unikanie uprawnień grupy docker.
- Decyzja: `git clone --branch v5.5.6` (commit `880a203ae603d08a94d06aa01e0d6761958e5e9e`) do `.toolchain/esp-idf`, narzędzia przez oficjalny `install.sh esp32s3` z `IDF_TOOLS_PATH=.toolchain/espressif` (archiwa weryfikowane SHA256 przez `idf_tools.py`). Linia 5.5 zamiast 6.x: W5500, esp-mqtt i cJSON są w drzewie IDF (w 6.x przeniesione do rejestru komponentów), mniej zależności sieciowych przy buildzie.
- Konsekwencje: ~2–3 GB w katalogu projektu (ignorowane przez Git). Odtworzenie: `scripts/setup-toolchain.sh`. Migracja do 6.x możliwa później (osobny ADR).

## ADR-003 — Przenośny rdzeń `gc_core` bez zależności od ESP-IDF
- Decyzja: model, walidacja konfiguracji, silnik, scheduler, polityka bezpieczeństwa, strefa czasowa, API (routing JSON), logika MQTT, uwierzytelnianie i kryptografia (SHA-256/HMAC/PBKDF2) w czystym C++17. Bez wyjątków i RTTI (zgodność z domyślną konfiguracją IDF). Synchronizacja przez `std::mutex`/`std::atomic` (wspierane przez pthread w IDF).
- JSON: cJSON 1.7.19 — na urządzeniu komponent `json` z IDF, na hoście identyczna kopia w `third_party/cjson` (MIT, skopiowana z submodułu IDF `b2890c8d`).
- Konsekwencje: symulator i testy hosta wykonują dokładnie ten sam kod decyzyjny co firmware.

## ADR-004 — Jeden właściciel stanu + ograniczona kolejka + priorytetowy STOP
- Decyzja: tylko `Controller` (wywoływany z jednego zadania) zmienia stan nawadniania. WWW, MQTT, DI i scheduler wysyłają `Command` do ograniczonej kolejki (`CommandBus`). STOP ALL ustawia dodatkowo atomową flagę sprawdzaną przed każdą komendą i w każdym ticku — nie może zginąć przy pełnej kolejce. Odpowiedzi synchroniczne (dla API) przez slot wyniku z timeoutem.
- Konsekwencje: brak wyścigów na stanie; latencja STOP ograniczona okresem ticku silnika (50 ms na urządzeniu).

## ADR-005 — Warstwa bezpieczeństwa wyjść (`SafeOutputs`) niezależna od silnika
- Decyzja: każde włączenie wyjścia przechodzi przez `SafeOutputs`, który wymusza: maks. jedna sekcja ON (master valve wyjątek), break-before-make (żadne inne wyjście sekcji nie może być ON/UNKNOWN), twardy limit czasu ON per wyjście (supervisor niezależny od deadline silnika), brak ON w stanie rozbrojonym/awarii, błąd zapisu → UNKNOWN + alarm krytyczny.
- Konsekwencje: błąd logiki silnika nie może otworzyć dwóch sekcji ani przekroczyć limitu.

## ADR-006 — UI odpytuje REST (polling), bez SSE/WebSocket w P0
- Kontekst: `esp_http_server` ma ograniczoną liczbę gniazd; długie połączenia komplikują obsługę i zużywają pamięć.
- Decyzja: panel pobiera `GET /api/v1/status` co 1–2 s. Zdarzenia przez `GET /api/v1/history?since=<seq>`.
- Konsekwencje: prostsza implementacja, identyczna w symulatorze i firmware. SSE możliwe jako P1.

## ADR-007 — Uwierzytelnianie: token sesji w nagłówku, provisioning kodem z konsoli
- Decyzja: `POST /api/v1/auth/login` zwraca losowy token (128 bit), przesyłany w `Authorization: Bearer`. Brak ciasteczek → brak wektora CSRF. Hasło: PBKDF2-HMAC-SHA256, sól 16 B, iteracje zapisane z hashem. Pierwsze uruchomienie: brak hasła → losowy kod setup w formacie `XXXXX-XXXXX` (alfabet bez znaków mylących, ~50 bitów) wypisany wyłącznie na konsoli USB (w symulatorze na stdout), ważny 30 min od startu, maks. 5 prób; ustawienie hasła wymaga kodu. Token w UI przechowywany w `sessionStorage` (znika po zamknięciu karty). PBKDF2: 10 000 iteracji (kompromis z czasem logowania na ESP32-S3; do zmierzenia w HIL), hasło 10–64 znaków. Sesje: maks. 8, bezczynność 30 min, bezwzględnie 12 h. Ograniczenie prób logowania (wykładnicze opóźnienie). Restrykcyjne CSP, brak inline JS, brak `innerHTML` dla danych.
- Konsekwencje: HTTP w LAN bez TLS — token może zostać podsłuchany w niezaufanej sieci; dokumentacja zaleca izolowany VLAN lub reverse proxy z TLS. Role read-only = P1.

## ADR-008 — Konfiguracja JSON, dwie kopie z CRC, sekrety osobno
- Decyzja: konfiguracja (bez sekretów) jako JSON z `schema_version` i `revision`. Zapis naprzemiennie do slotów A/B (NVS blob na urządzeniu, pliki z `fsync`+`rename` na hoście) z nagłówkiem: magic, wersja, revision, długość, CRC32. Odczyt wybiera najnowszy poprawny slot. Sekrety (hash hasła, hasło MQTT) w osobnej przestrzeni, nigdy w eksporcie.
- Konsekwencje: przerwany zapis nie niszczy poprzedniej poprawnej konfiguracji.

## ADR-009 — Czas: monotoniczny dla deadline, UTC dla harmonogramu, reguły POSIX TZ w rdzeniu
- Decyzja: deadline i limity wyłącznie z zegara monotonicznego. Harmonogram: każde wystąpienie (program, data lokalna, slot) przeliczane na chwilę UTC; okno oceny (ostatni_UTC, teraz_UTC]. Nieistniejąca godzina lokalna (wiosna) → pominięta z logiem; niejednoznaczna (jesień) → pierwsze wystąpienie, deduplikacja. Skok czasu > 120 s lub wstecz → brak catch-up, log. Czas nieważny → brak startów automatycznych + alarm ostrzegawczy. Strefa: reguła POSIX `CET-1CEST,M3.5.0,M10.5.0/3` (Europe/Warsaw) parsowana w rdzeniu.

## ADR-010 — MQTT/HA: przyciski + liczba zamiast przełącznika, odrzucanie retained
- Decyzja: encje HA: `button` start/stop, `number` czasu ręcznego (ograniczony do max sekcji), `binary_sensor`/`sensor` stanu. Brak encji `switch` dla przekaźników. Komendy z flagą retain odrzucane; clean session; komendy w ciągu 3 s po (re)subskrypcji odrzucane; duplikaty nie przedłużają podlewania (start działającej/zakolejkowanej sekcji odrzucany). Uzbrajanie przez MQTT domyślnie wyłączone (`mqtt.allow_arm=false`); rozbrajanie i STOP dozwolone.

## ADR-011 — Narzędzia hosta bez dodatkowych zależności
- Decyzja: własny minimalny framework testów, własny minimalny serwer HTTP/1.1 (jedno żądanie na połączenie, wątek na klienta, maks. 16 jednocześnie, limity nagłówków 8 KB i treści 32 KB, statyczne pliki tylko z białej listy) i klient MQTT 3.1.1 (QoS0/1, LWT, keepalive, reconnect z backoffem) dla symulatora. Pinned `cmake==3.31.6`, `ninja==1.11.1.4` w `.venv`.
- Konsekwencje: brak bibliotek systemowych do instalacji (brak sudo). Klient MQTT symulatora nie trafia do firmware (tam esp-mqtt).

## ADR-012 — Commissioning jako osobna konfiguracja tego samego projektu
- Decyzja: `CONFIG_GC_COMMISSIONING=y` (plik `sdkconfig.defaults.commissioning`, katalog `build-esp-commissioning`) kompiluje `run_commissioning()` zamiast normalnej aplikacji: REPL na konsoli USB (`info`, `i2c_scan`, `relays`, `all_off`, `relay_pulse`, `reset_test`, `di`, `rtc`, `eth`, `reboot`), test pojedynczego przekaźnika tylko lokalnie z konsoli, ze słowem `CONFIRM`, wyłącznie gdy wszystkie wyjścia potwierdzone OFF, limit 5 s. Brak WWW, brak MQTT, brak silnika i harmonogramów. `scripts/build.sh` sprawdza, że flaga jest ustawiona tylko w tym obrazie.

## ADR-013 — Polityka po restarcie: zawsze rozbrojony
- Decyzja: po każdym starcie tryb `disarmed`, brak wznowienia przerwanego cyklu. Opcja automatycznego uzbrojenia nie jest zaimplementowana (wymaga osobnej walidacji — SAFETY.md).
- Zmiana 2026-12-14: opcjonalne uzbrojenie i wznowienie po zaniku zasilania — ADR-040 (domyślnie wyłączone; bez nich ta polityka obowiązuje nadal).

## ADR-014 — Partycje 16 MB z dwiema partycjami OTA
- Decyzja (`partitions.csv`, zweryfikowane przez build IDF): `nvs` 0x9000 / 128 KB, `otadata` 0x29000 / 8 KB, `ota_0` 0x30000 / 3 MB, `ota_1` 0x330000 / 3 MB, `history` 0x630000 / 1 MB (trwała historia, ADR-020), `coredump` 0x730000 / 64 KB; ~8,8 MB rezerwy. Brak `phy_init` (W5500 nie używa kalibracji RF; Wi-Fi nieużywane). Obraz sterownika ≈ 0,78 MB (75% partycji wolne), commissioning ≈ 0,45 MB.
- Rollback aplikacji włączony (`CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE`); nowy obraz oznaczany jako poprawny po 30 s pracy silnika. OTA przez WWW = P1 (nie zaimplementowane).

## ADR-015 — Testowy broker MQTT: amqtt w venv zamiast Dockera
- Kontekst: brak mosquitto i podmana; Docker tylko rootful (grupa `docker`), na hoście działają produkcyjne kontenery. CLAUDE.md zabrania zmian usług hosta i zaleca unikanie uprawnień Dockera.
- Decyzja: czysto-pythonowy broker `amqtt==0.12.2` (zależności przypięte w `tools/mqtt-test/requirements.lock`) w `.venv-mqtt`, uruchamiany jako zwykły użytkownik wyłącznie na 127.0.0.1 (`scripts/mqtt-test-broker.sh`, port 18883; test integracyjny używa własnej instancji na 18893). Brak `$SYS`, websocketów i trwałości.
- Konsekwencje: brak izolacji kontenerowej, ale też brak nowych uprawnień; broker nie jest osiągalny z sieci. Testy z mosquitto (ACL, TLS) — po decyzji użytkownika (rootless podman / VM).

## ADR-016 — Konsola na USB Serial/JTAG, PSRAM wyłączony
- Kontekst: wiki Waveshare opisuje tylko złącze USB-C podłączone do natywnego USB ESP32-S3 (brak mostka UART). Wariant modułu (N16R8, octal PSRAM) niepotwierdzony fizycznie.
- Decyzja: `CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG=y`; PSRAM wyłączony (firmware mieści się w SRAM: DIRAM ~22% zajęte statycznie). Flash 16 MB, DIO 80 MHz (bezpieczny tryb dla każdego modułu WROOM-1).
- Konsekwencje: do potwierdzenia w HIL-01 (port, flash ID, PSRAM). Włączenie PSRAM po weryfikacji modułu jest prostą zmianą `sdkconfig.defaults`.
- Aktualizacja 2026-12-13: HIL-01 potwierdził 8 MB PSRAM w obudowie; od 0.4.0 PSRAM włączony (ADR-033).

## ADR-017 — STOP ALL wymaga uwierzytelnienia w API
- Kontekst: STOP jest kierunkiem bezpiecznym, ale nieuwierzytelniony endpoint pozwoliłby każdemu w LAN rozbrajać system (odmowa podlewania) i generować zdarzenia.
- Decyzja: `POST /api/v1/stop` wymaga tokenu, ale omija limit żądań i kolejkę poleceń (priorytetowa flaga). Lokalny STOP bez sieci: przycisk na wejściu DI z funkcją `stop` (ADR-021), przycisk w panelu, MQTT `cmd/stop`, zdjęcie zasilania zaworów.

## ADR-018 — MQTT: subskrypcja `cmd/#` we własnym namespace, publikacja przez kolejkę
- Decyzja: jedna subskrypcja `<base_topic>/<device_id>/cmd/#`; parser akceptuje wyłącznie znane polecenia (inne → `unknown_command`), nie istnieje polecenie przekaźnika. Na urządzeniu publikacje z `MqttBridge` trafiają do ograniczonej kolejki (64 wiadomości), opróżnianej przez zadanie serwisowe bez trzymania blokady mostu — esp-mqtt wywołuje zdarzenia pod własną blokadą API, a bezpośrednia publikacja spod blokady mostu groziłaby odwróceniem kolejności blokad. Discovery publikowane partiami po 8.
- Konsekwencje: przy przepełnieniu kolejki publikacja stanu jest pomijana (licznik `publish_failures`), następna zmiana stanu publikuje pełny snapshot.

## ADR-019 — Zapis NVS i flash poza zadaniem silnika
- Decyzja: zadanie silnika (prio 16 od v0.2.0, wcześniej 10 — ADR-023; TWDT) nie wykonuje zapisów NVS ani flash. Stan deduplikacji harmonogramu i historia są przekazywane do zadania serwisowego (prio 3), konfiguracja zapisywana w kontekście zadania HTTP. 
- Konsekwencje / ryzyko: kasowanie sektora flash (historia co ~30 zdarzeń, NVS) na ESP32-S3 wstrzymuje cache i może opóźnić oba rdzenie o kilkadziesiąt ms (typowo ~45 ms, w najgorszym razie setki ms wg kart katalogowych pamięci). Wpływ na latencję STOP do zmierzenia w HIL-12/HIL-16.

## ADR-020 — Trwała historia w surowej partycji (log-structured ring)
- Decyzja: `gc::HistoryStore` na interfejsie `IFlashRegion` (partycja `history` na urządzeniu, plik `sim-data/history.bin` emulujący NOR w symulatorze). Sektory 4 KB z nagłówkiem (magic `GCH1`, format, numer generacji, rozmiar rekordu, CRC32) i rekordami 132 B z CRC32. Zapis sekwencyjny; po zapełnieniu kasowany jest następny (najstarszy) sektor. Rekord przerwany zanikiem zasilania nie przechodzi CRC i jest pomijany; slot nigdy nie jest używany ponownie. Sektor bez poprawnego nagłówka (przerwane kasowanie) traktowany jako pusty. Pojemność 1 MB ≈ 7 600 zdarzeń; zużycie: każdy sektor kasowany raz na ~7 600 zdarzeń.
- Numeracja zdarzeń kontynuowana po restarcie z przerwą równą rozmiarowi kolejki zapisu (128), aby numer `seq` nigdy nie został użyty dwukrotnie. Kolejka zapisu ograniczona; przepełnienie liczone (`dropped`), nigdy nie blokuje silnika.
- Alternatywy odrzucone: LittleFS/SPIFFS (większy kod, nieprzewidywalne czasy GC), NVS (nieodpowiedni do logu). microSD = P1, wymaga walidacji GPIO45.

## ADR-021 — Funkcja wejścia „stop”
- Decyzja: wejście DI z funkcją `stop` po aktywacji (z debounce) wykonuje STOP ALL z `origin=input`. Uzbrojenie jest odrzucane (`stop_input_active`), gdy takie wejście jest aktywne **albo jego stan jest nieznany** (np. przed pierwszym stabilnym odczytem, po błędzie odczytu) — zachowanie fail-safe dla przełącznika NC.
- Konsekwencje: to nadal STOP programowy (firmware musi działać). Nie zastępuje sprzętowego odcięcia zasilania zaworów (SAFETY.md).

## ADR-022 — Modbus RTU: rdzeń i symulator teraz, urządzenie po HIL i asynchronicznym workerze
- Źródło mapy rejestrów: wiki Waveshare „Modbus RTU Relay” (protokół V3, sprawdzone 2026-12-10): FC05 cewki 0x0000–0x0007 (FF00/0000), 0x00FF wszystkie, FC01 status od 0x0000 (bit0 = przekaźnik 1), FC03 0x8000 wersja, domyślnie 9600 8N1 (tabela wariantu C), adres ustawiany tylko komendą (0x4000), brak w dokumentacji domyślnego adresu. Ramki przykładowe z wiki są wektorami testowymi CRC (`test_modbus.cpp`).
- Ustalenia bezpieczeństwa z dokumentacji: brak jakiegokolwiek watchdoga utraty komunikacji; wariant (C) ma przekaźniki bistabilne, które „zapisują stan przy wyłączeniu i przywracają po włączeniu”; automatyczne wyłączenie po „flash on” (0x02xx) nie jest opisane, a stara wersja protokołu (V1) ma sprzeczne znaczenie 0x02/0x04 — dlatego „flash on/off” nie jest używany.
- Decyzja: `ModbusMaster` (FC01/03/05, CRC16, timeout ≤ 500 ms, ≤ 2 powtórzenia, wyjątki bez powtórzeń) i `ModbusRelayDriver` w rdzeniu; w symulatorze (`--modbus`) moduły `mb1..mb3` na symulowanej magistrali 9600 bit/s z rzeczywistymi opóźnieniami timeoutów i wstrzykiwaniem awarii. **Na urządzeniu niepodłączone** (brak transportu UART/RS485 w tej wersji).
- Pomiar w symulatorze (moduł odłączony, timeout 100 ms, 1 powtórzenie): latencja STOP 400–540 ms (przed poprawką `SafeOutputs`: ≥ 2000 ms). Synchroniczne wywołania Modbus w zadaniu silnika nie spełniają celu 250 ms → przed włączeniem na urządzeniu: osobne zadanie Modbus z kolejką poleceń, lokalne wyjścia wyłączane przed magistralą, potwierdzenie stanu asynchronicznie.
- Warunki użycia z wodą (SAFETY.md): niezależny, normalnie zamknięty zawór główny lub odcięcie zasilania zaworów sterowane z lokalnego przekaźnika; testy HIL-13 (odpięcie A/B, restart MCU, zanik zasilania modułu).
- Aktualizacja v0.2.0: asynchroniczny worker i transport UART zostały zaimplementowane (ADR-023); synchronicznego `ModbusRelayDriver` nie wolno rejestrować w `SafeOutputs` na urządzeniu (zostaje dla testów i jako referencja protokołu).

## ADR-023 — Asynchroniczny Modbus, blokada wyjść zewnętrznych i utwardzenie po audycie v0.1.0
- **Modbus:** `AsyncModbusRelayDriver` (implementacja `IOutputDriver`) tylko zapamiętuje polecenia; magistralą zarządza wyłącznie `ModbusWorker` — na urządzeniu w osobnym zadaniu FreeRTOS `gc_modbus` (prio 4, stos 4 KB, poza TWDT), w symulatorze w osobnym wątku. Silnik nigdy nie czeka na RS485, więc STOP lokalnych wyjść nie zależy od magistrali. Wyjście zdalne jest potwierdzone dopiero odczytem FC01 (`pending()` blokuje kolejne starty do potwierdzenia); przekaźnik włączony bez polecenia jest natychmiast wyłączany.
- **Blokada:** `kOutputsLocked = true` w kodzie platformy: worker tylko odczytuje stan (FC01, wersja 0x8000), nigdy nie zapisuje; moduł nie jest rejestrowany w `SafeOutputs`, więc sekcje na `mb*` nie przejdą walidacji. Domyślnie cały monitor jest wyłączony (`CONFIG_GC_MODBUS_ENABLE=n`). Odblokowanie wymaga zmiany kodu po HIL-13 (echo, adres 0x4000, timeouty, odpięcie A/B, zanik zasilania modułu) i nowego ADR.
- **Sekcje zdalne:** walidacja konfiguracji wymaga włączonego zaworu głównego na wyjściu **lokalnym**, gdy którakolwiek sekcja jest na wyjściu zdalnym (`remote_requires_local_master`) — moduł Modbus nie ma watchdoga komunikacji, a jego przekaźniki bistabilne pamiętają stan.
- **STOP a kolejka poleceń:** polecenia uruchamiające i zmiany trybu zakolejkowane przed STOP są anulowane (`cancelled_by_stop`); polecenie, na które wywołujący przestał czekać (timeout), nie wykona się później.
- **Priorytet silnika 16:** powyżej zadania odbiorczego W5500 (15), poniżej lwIP (18) i esp_timer (22) — burza pakietów w LAN nie może zagłodzić pętli bezpieczeństwa. Do potwierdzenia pomiarem w HIL-12/HIL-16.
- **API:** nagłówek `Host` musi być adresem IP, `localhost`, nazwą jednoczłonową lub nazwą w domenie lokalnej (`.local`, `.lan`, `.home`, `.home.arpa`, `.internal`, `.localdomain`) — ochrona przed DNS rebinding; `Origin`, jeśli obecny, musi zgadzać się z `Host`; POST/PUT z treścią wymaga `Content-Type: application/json`. Drzewo JSON ograniczone do 4096 węzłów i głębokości 16 (sterta ESP32).
- **RTC PCF85063:** czas uznawany za ważny tylko ze znacznikiem GardenControl w RAM_byte, przy STOP=0, trybie 24 h i poprawnym BCD; zapis zatrzymuje zegar na czas zapisu.
- **OTA:** obraz potwierdzany po 30 s tylko, gdy ekspander przekaźników działa, pętla silnika żyje i tryb ≠ FAULT; w przeciwnym razie bootloader wróci do poprzedniego obrazu przy następnym resecie.
- Konsekwencje: brak zmian formatu konfiguracji; konfiguracje z sekcjami zdalnymi bez lokalnego zaworu głównego są odrzucane (dotyczy tylko symulatora `--modbus`). Klienci API muszą wysyłać `Content-Type: application/json`.


## ADR-024 — Architektura hybrydowa: autonomiczny sterownik + opcjonalny GardenControl Server
- Kontekst (2026-12-11): właściciel zmienia architekturę docelową na hybrydową — firmware ESP32 + centralna aplikacja serwerowa w Dockerze, z zachowaniem samodzielnej pracy sterownika.
- Decyzja: sterownik pozostaje jedynym wykonawcą i źródłem prawdy o wyjściach i obowiązującej konfiguracji; serwer jest opcjonalnym klientem (MQTT + REST v1), bez żadnej ścieżki do przekaźników poza kolejką `CommandBus`. Lokalny panel WWW zostaje jako interfejs awaryjny/serwisowy. Brak store-and-forward poleceń. Szczegóły: `docs/HYBRID_ARCHITECTURE.md`.
- Konsekwencje: rdzeń bezpieczeństwa bez zmian; rozszerzenia firmware wyłącznie addytywne w warstwie komunikacji. Wydanie 0.2.0 (tag `v0.2.0`, `master`) pozostaje wersją do testów HIL; prace na gałęzi `feature/hybrid-server`.

## ADR-025 — Protokół serwer↔sterownik `proto` 1 (GardenControl Link)
- Decyzja: wersjonowanie liczbą `proto` (0.2.0 = 0); nowe tematy `B/meta` (retained: wersja, `boot_id`, `config_revision`, `history_last_seq`, `caps`) i `B/event` (strumień historii, niezachowywany); `cmd_result` z `proto`/`boot_id`/`ts` i `request_id` także dla STOP; `mode` jako JSON; `revision` w `state`; `boot_id` w `GET info`/`status`. Strumień zdarzeń jest pobierany przez most MQTT z RAM-owego `EventLog` w `poll()` — nic nie jest wywoływane z wątku silnika. REST: tokeny API (`gct_` + 64 hex, maks. 4, w NVS tylko SHA-256), bez prawa do zarządzania hasłem, tokenami i sekretem MQTT; zmiana hasła unieważnia tokeny (najpierw usuwane tokeny — przy błędzie zapisu hasło pozostaje bez zmian). Synchronizacja konfiguracji przez `expected_revision` (konflikty rozstrzyga użytkownik), historii przez `history?since=`. Specyfikacja: `docs/PROTOCOL.md`, schematy `shared/protocol/`.
- Alternatywy odrzucone: przechowywanie hasła administratora sterownika w serwerze (sekret wielokrotnego użytku, brak odwołania); push zdarzeń z listenera `EventLog` (wywoływany pod blokadą dziennika z wątku silnika — ryzyko opóźnienia pętli bezpieczeństwa przy wolnym transporcie); store-and-forward poleceń (odtworzenie startu po długiej przerwie).
- Konsekwencje: obraz +~6 KB; firmware 0.2.0 obsługiwany przez serwer w trybie ograniczonym (tylko MQTT).

## ADR-026 — Monorepo bez przenoszenia firmware przed HIL
- Decyzja: nowe katalogi `server/` (backend + frontend) i `shared/protocol/`; firmware pozostaje w katalogu głównym (ESP-IDF, skrypty, `dist/`, instrukcje HIL zależą od ścieżek). Przeniesienie do `firmware/` dopiero po HIL, jako osobna zmiana z porównaniem obrazów. `installer/` odłożony (instalacja = `compose.yaml` + `docs/SERVER.md`).

## ADR-027 — Stos serwera
- Decyzja: Python 3.13 + FastAPI 0.167, uvicorn 0.56 (+ websockets 17.4), aiomqtt 2.5.1 (paho-mqtt 2.2), httpx 0.29; SQLite przez moduł standardowy `sqlite3` (WAL, migracje `PRAGMA user_version`, bez ORM); hasła użytkowników `hashlib.scrypt`; sesje w ciasteczku `HttpOnly; SameSite=Strict` + nagłówek `X-CSRF-Token`. Frontend: React + TypeScript + Vite + Tailwind CSS + komponenty w stylu shadcn/ui (kod komponentów w repozytorium, bez CLI shadcn) + Apache ECharts; PWA z ręcznie napisanym service workerem (bez workbox). Zależności przypięte (`server/backend/requirements*.lock`, `package-lock.json`), instalacja npm z `--ignore-scripts`.
- Konsekwencje: brak natywnych zależności Pythona poza kołami binarnymi `pydantic_core`/`rpds-py` (tylko testy); obraz Dockera wieloetapowy.

## ADR-028 — CI/CD na GitHub Actions bez automatycznej stabilizacji i wdrożeń
- Kontekst: projekt publiczny na GitHubie, firmware bez walidacji sprzętowej, opcjonalny serwer w Dockerze.
- Decyzja: workflowy GitHub Actions (`docs/CI_CD.md`) wywołują wyłącznie skrypty repozytorium (`setup-dev.sh`, `test.sh`, `lint.sh`, `build.sh`, `security-scan.sh`, `package_release.py`, `build_installer.py`), więc każdy krok da się wykonać lokalnie. Joby uruchamiane według zmienionych ścieżek (własny skrypt, bez akcji firm trzecich) z jednym wymaganym statusem `ci-ok`. Akcje tylko `actions/*`, `docker/*`, `github/codeql-action`, przypięte do podpisanych commitów domyślnej gałęzi; narzędzia z hashami/SHA-256. `permissions: {}` + uprawnienia per job; brak sekretów repozytorium. Wydania z tagów zawsze jako pre-release `UNVERIFIED_HARDWARE`; stabilizacja tylko ręcznym workflow z bramką raportu HIL (SHA-256 testowanych obrazów = zasoby wydania). Obraz serwera w GHCR po merge'u do `master` (`edge`, `sha-…`) i z tagów (`<wersja>`), nigdy `latest`; brak wdrożeń. Instalator ESP Web Tools na GitHub Pages z biblioteką dołączoną lokalnie (bez CDN) i blokadą przycisków do potwierdzenia warunków bezpieczeństwa. Wydania i publikacje bez cache (zatruwanie cache).
- Konsekwencje: obraz serwera instaluje aktualizacje bezpieczeństwa Debiana przy budowie (`apt-get upgrade`) — bramka skanu blokuje podatności High/Critical z dostępną poprawką. Uruchomienie wymaga od właściciela ustawień repozytorium (ruleset, środowiska, Pages) — `docs/CI_CD.md` rozdz. 7.

## ADR-029 — Licencja Apache-2.0 i układ dokumentacji
- Kontekst: repozytorium publiczne bez licencji (LIC-1 z audytu) — kod widoczny, ale bez prawa użycia; dokumentacja rozproszona w katalogu głównym (raport audytu, notatki wydania, prompty agenta).
- Decyzja: własny kod i dokumentacja na licencji **Apache-2.0** (`LICENSE`, kanoniczny tekst; `REUSE.toml` — przypisanie licencji bez dopisywania nagłówków do plików źródłowych, aby nie zmieniać numeracji linii, a więc i obrazów firmware). Uzasadnienie: zgodność z ekosystemem (ESP-IDF, ESP Web Tools — Apache-2.0), jawna licencja patentowa, brak warunku copyleft dla instalacji domowych. Kod firm trzecich zachowuje licencje (cJSON — MIT). Dokumentacja: `README.md` dla odwiedzających (opis, zrzuty z symulatora, szybki start), indeks `docs/README.md`, `SECURITY.md`, `CONTRIBUTING.md`; raport audytu → `docs/AUDIT_REPORT.md`, notatki wydania → `docs/releases/`, prompty i opis pracy z agentem → `docs/development/`.
- Konsekwencje: wkład przyjmowany na Apache-2.0 (sekcja 5). Zmiana licencji w przyszłości wymaga zgody autorów wkładu.

## ADR-030 — Lokalna sygnalizacja: dioda RGB i brzęczyk
- Kontekst: płytka ma diodę WS2812 (GPIO38) i brzęczyk sterowany PWM (GPIO46, pin strapping) — źródła S1, S3, S4 w `HARDWARE_VALIDATION.md`. Do 0.3.0-dev firmware tylko wyciszał brzęczyk przy starcie. Funkcja P1; właściciel zdecydował 2026-12-11 o implementacji przed HIL.
- Decyzja: sygnalizacja wyłącznie informacyjna, poza ścieżką bezpieczeństwa.
  - Logika w `gc_core` (`signals.hpp`): planner na czasie monotonicznym i runner czytający tylko migawkę silnika i dziennik zdarzeń. Testy na hoście, ten sam kod w symulatorze.
  - Na urządzeniu osobne zadanie o priorytecie 2 (poniżej wszystkich zadań sterujących), poza task watchdog.
  - Dioda przez RMT z wbudowanym enkoderem bajtów ESP-IDF (czasy z przykładu `led_strip_simple_encoder`), bez komponentu `led_strip` z rejestru — bez nowej zależności. Brzęczyk przez LEDC (50 %, `CONFIG_GC_BUZZER_FREQ_HZ`).
  - Dioda gaszona w `board_early_init()` zaraz po bezpiecznej inicjalizacji przekaźników, bo WS2812 zachowuje kolor przez reset MCU.
  - Stany diody: priorytety, kolory i miganie w `docs/API.md` („Sygnalizacja”).
  - Dźwięki: potwierdzenie STOP także w ciszy nocnej (ktoś jest przy sterowniku). Alarm krytyczny powtarzany co 10 min do potwierdzenia; potwierdzenie wycisza, a dioda dalej pokazuje FAULT. Sygnały podlewania domyślnie wyłączone.
  - Cisza nocna wymaga ważnego czasu: bez niego nie obowiązuje.
  - Test (`POST signals/test`) ignoruje wyłączenie i ciszę nocną, bo to jawne polecenie użytkownika.
- Konsekwencje:
  - Nowa sekcja konfiguracji `signals` (brak = wartości domyślne, zgodność wstecz). Nie jest chroniona przed tokenem API.
  - Pole `signals` w `GET status`; polecenia `led` i `beep` w obrazie commissioning; HIL-24 i HIL-25 wymagane od 0.3.0.
  - Obraz sterownika większy o ok. 29 KB (sterowniki RMT i LEDC).
  - Kolejność kolorów (GRB), typ brzęczyka i częstotliwość pozostają niepotwierdzone do HIL; obie wartości można zmienić w Kconfig bez zmiany kodu.
  - Aktualizacja 2026-12-13 (HIL-24/25): dioda na płytce przyjmuje RGB (`GC_LED_ORDER_GRB` domyślnie `n`), brzęczyk sterowany PWM brzmi najlepiej przy 4000 Hz (`GC_BUZZER_FREQ_HZ` domyślnie 4000).

## ADR-031 — Niezależne odcięcie zasilania zaworów po wynikach HIL-04 i HIL-07
- Kontekst: na płytce (2026-12-13) przekaźnik włączony przed wejściem w tryb pobierania ROM zostaje włączony przez cały postój (HIL-04). Przy awarii I2C przekaźnika nie da się wyłączyć programowo (HIL-07). TCA9554 nie ma linii resetu, a w trybie pobierania nie działa żaden kod GardenControl. Hak w bootloaderze 2. stopnia nie obejmuje trybu pobierania.
- Decyzja: niezależne odcięcie zasilania zaworów (wyłącznik 24 VAC albo zawór główny NC sterowany poza ekspanderem) jest warunkiem instalacji z wodą. Przed wgrywaniem firmware, podłączeniem USB do komputera i otwarciem konsoli: STOP i odcięcie zasilania zaworów. Zasady w `SAFETY.md`. Bez zmiany firmware i bez haka w bootloaderze (zysk tylko w oknie około 0,2 s po resecie).
- Konsekwencje: HIL-04 zostaje opisanym ograniczeniem sprzętu. O tym, czy bramka wydania stabilnego może go przyjąć z tym warunkiem, decyduje właściciel. Instrukcja instalacji musi opisać odcięcie, zanim zawory zostaną podłączone.

## ADR-032 — Aktualizacja firmware przez panel lokalny (OTA) bez podpisu, z blokadą konserwacji i rollbackiem
- Kontekst: wgrywanie przez USB przełącza układ w tryb pobierania, w którym przekaźnik zostaje włączony (HIL-04), i wymaga komputera przy płytce. Tablica partycji ma dwa sloty aplikacji po 3 MB, rollback bootloadera jest włączony (`CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE`). REQUIREMENTS P1: OTA przez lokalne WWW, zakaz podczas podlewania, rollback.
- Decyzja:
  - `POST /api/v1/ota` tylko z sesją hasła (token API serwera nie może), strumieniowo (dedykowany handler HTTP, bez buforowania obrazu w RAM).
  - Warunki sprawdza silnik przy zakładaniu blokady konserwacji (`CmdType::SetMaintenance`): rozbrojony, nic nie pracuje ani nie czeka, wyjścia potwierdzone OFF. Blokada odrzuca uzbrojenie i zmianę konfiguracji do restartu lub błędu, wygasa po 10 min. STOP działa zawsze.
  - Kontrola obrazu: znacznik typu `GC-IMAGE-KIND:controller;` / `…commissioning;` wyszukiwany w strumieniu (skaner trzyma znaczniki zaciemnione XOR, więc obraz zawiera tylko własny), opcjonalny SHA-256 z `SHA256SUMS`, kontrola ESP-IDF (`esp_ota_end`: format, układ, suma, dołączony SHA-256) i nazwa projektu.
  - **Bez podpisu** — decyzja właściciela 2026-12-13 („tylko integralność”). Autentyczność zapewnia hasło panelu.
  - Nowy obraz startuje na próbę (`ESP_OTA_IMG_PENDING_VERIFY`). Logika `gc::ota_health` w `gc_core`: zatwierdzenie po 60 s, gdy przekaźniki są zainicjowane i wyłączone, NVS i konfiguracja w porządku, serwer WWW działa, silnik publikuje migawki. Brak zdrowia po 180 s albo restart przed zatwierdzeniem → rollback. Łącze sieciowe nie jest wymagane (kabel może być wyjęty).
  - Symulator: te same kontrole w routerze, zapis symulowany (nagłówek obrazu i deskryptor aplikacji), bez restartu.
- Konsekwencje:
  - Obrazy sprzed 0.4.0 nie mają znacznika, więc nie da się do nich wrócić przez OTA (tylko USB).
  - W trakcie wysyłania (kilka sekund) jedyny wątek serwera WWW jest zajęty; STOP z DI i MQTT działa.
  - Nowe kody błędów `must_disarm`, `maintenance`, `ota_*`; pole `maintenance` w `GET status`; `ota` w diagnostyce; zdarzenia `ota_*`, `maintenance_*`.
  - HIL-26 wymagany od 0.4.0. Wysyłanie aktualizacji z GardenControl Server (H9) wymagałoby osobnej decyzji, bo token celowo nie ma tego prawa.

## ADR-033 — Wi-Fi jako drugie łącze i włączenie PSRAM
- Kontekst: wymaganie P1 „Wi-Fi jako alternatywa”. Właściciel ma antenę do złącza U.FL (moduł WROOM-1U). Stos Wi-Fi potrzebuje około 50–60 KB RAM, a w HIL-16 najmniejszy wolny heap wynosił 94 KB. HIL-01 potwierdził 8 MB PSRAM octal w obudowie.
- Decyzja:
  - `network.mode`: `ethernet` (domyślnie), `wifi` albo `both`. W trybie `both` Ethernet ma wyższy priorytet trasy domyślnej (`esp_netif_set_route_prio`). HTTP, SNTP i MQTT startują, gdy działa którekolwiek łącze.
  - Tylko klient (STA), WPA2/WPA3 (próg `WIFI_AUTH_WPA2_PSK`, PMF możliwe), DHCP, ponowne łączenie z odstępem 1–60 s, kraj z Kconfig. Bez punktu dostępowego do konfiguracji i bez automatycznego przełączania łącza — osobne ryzyka, na później.
  - Hasło Wi-Fi jak hasło MQTT: osobny sekret tylko do zapisu (`POST secrets/wifi`), wyłącznie sesja hasła; sekcja `network` już jest chroniona przed tokenem. Sterownik Wi-Fi trzyma dane tylko w RAM (`WIFI_STORAGE_RAM`), bez drugiej kopii w NVS.
  - PSRAM: `CONFIG_SPIRAM` octal 80 MHz, `IGNORE_NOTFOUND` (start bez PSRAM), malloc dla bloków > 16 KB, bufory Wi-Fi i lwIP w PSRAM.
  - Commissioning: `wifi_scan` (tylko skanowanie) i rozmiar PSRAM w `info`.
- Konsekwencje: obraz sterownika większy o około 330 KB (1,17 MB, 62 % slotu wolne). Zmiany sieci działają po restarcie. Wi-Fi nie wpływa na ścieżkę bezpieczeństwa: STOP z DI działa bez sieci. HIL-27 wymagany od 0.4.0 (PSRAM, zasięg, ponowne łączenie, brownout przy nadawaniu z zasilaniem USB).

## ADR-034 — Aktualizacja firmware z GardenControl Server: uprawnienie przy tokenie
- Kontekst: właściciel chce wysyłać aktualizacje z serwera (2026-12-13). ADR-032 dopuszczał tylko sesję hasła. Bez podpisu
  obrazów każdy, kto może wysłać obraz, może wgrać dowolny firmware ze znacznikiem GardenControl.
- Decyzja (właściciel wybrał „Uprawnienie przy tokenie”, bez podpisu):
  - Token API ma flagę `firmware`, domyślnie wyłączoną, nadawaną tylko przy tworzeniu tokenu w sesji hasła (panel
    sterownika). Token nie może tworzyć tokenów, więc nie nada sobie uprawnienia. Zapis `t2` tylko dla tokenów z flagą;
    pozostałe zostają w formacie `t1` czytelnym dla 0.3.x.
  - `POST ota` przyjmuje sesję albo token z flagą. Pozostałe warunki ADR-032 bez zmian (blokada konserwacji w silniku,
    rozbrojony, wyjścia wyłączone, kontrola obrazu, próbny start z powrotem).
  - Serwer wysyła tylko obrazy **zweryfikowane**: pobrane z wydania GitHub `GC_RELEASES_REPO` i zgodne z `SHA256SUMS`
    wydania (wersja z tagu, znacznik obrazu sterownika). Pobranie tylko na żądanie administratora. Wysyłka jako zadanie
    w tle, wynik w Ustawienia → Firmware i w dzienniku audytu.
  - Atestacji pochodzenia serwer nie sprawdza (wymagałoby klienta Sigstore w obrazie serwera); do rozważenia razem
    z podpisem obrazów.
- Konsekwencje: przejęcie serwera z tokenem z flagą pozwala wgrać obcy obraz ze znacznikiem — świadomie przyjęte ryzyko
  (domyślnie wyłączone, jawne ostrzeżenie w panelu). Silnik i STOP nie zależą od serwera. HIL-26 obejmuje też wysyłkę
  z serwera.

## ADR-035 — Zakres wersji stabilnej: HIL-04 jako przyjęte ograniczenie, Modbus poza zakresem (2026-12-13)
- Kontekst: bramka wersji stabilnej (`check_hil_report.py`) wymagała `PASS` dla HIL-01…HIL-27. HIL-04 nie może
  przejść: przekaźnik włączony przed wejściem w tryb pobierania ROM zostaje włączony, czego firmware nie zmieni
  (ADR-031). HIL-13 wymaga modułu Modbus RTU Relay, którego właściciel nie planuje używać w wersji stabilnej.
- Decyzja właściciela:
  - HIL-04 jest przyjętym ograniczeniem sprzętu. Warunek: niezależne odcięcie zasilania zaworów (ADR-031,
    `SAFETY.md`) i STOP z odcięciem przed wgrywaniem firmware lub podłączeniem USB. Raport HIL wpisuje `ACCEPTED`,
    bramka przyjmuje tę wartość tylko dla HIL-04.
  - Modbus RTU jest poza zakresem wersji stabilnej od 0.4.0. Obrazy wydania są budowane bez
    `CONFIG_GC_MODBUS_ENABLE` (domyślnie wyłączone). Bramka nie wymaga HIL-13 i sprawdza w `sdkconfig` z paczki
    wydania, że Modbus nie jest włączony.
- Konsekwencje: wersja stabilna nie obsługuje rozszerzenia wyjść przez RS485. Włączenie Modbus wymaga HIL-13 `PASS`
  w raporcie. Opis ograniczenia HIL-04 musi być w instrukcji instalacji i w notach wydania stabilnego.

## ADR-036 — Obraz testowy z symulacją awarii I2C (HIL-07, HIL-24, HIL-25) (2026-12-13)
- Kontekst: obraz sterownika nie ma bezpiecznego sposobu wywołania awarii ekspandera przekaźników, a od tego zależą
  HIL-07 (alarm, stan „nieznany”), kolor FAULT w HIL-24 i alarm krytyczny w HIL-25. Commissioning ma `i2c_fault`, ale
  nie uruchamia logiki sterownika.
- Decyzja właściciela: osobny obraz testowy. Opcja `CONFIG_GC_BENCH_FAULT_INJECT` (domyślnie wyłączona) dodaje
  `POST /api/v1/bench/i2c_fault` (tylko sesja hasła, 100–60000 ms): uchwyt TCA9554 wskazuje na wolny adres I2C, więc
  sterownik dostaje prawdziwe błędy magistrali, a po czasie wraca. Ten sam mechanizm co `i2c_fault` w commissioning.
  Obraz zgłasza `hw_status` `BENCH_TEST`, panel i serwer pokazują to wyraźnie.
- Zabezpieczenia: budowany tylko przez `scripts/build-bench.sh` do `dist/<wersja>-bench/`; `scripts/build.sh`
  odmawia, gdy opcja trafi do obrazu wydania; bramka wersji stabilnej odrzuca wydanie z tą opcją w `sdkconfig`.
- Konsekwencje: wyniki HIL-07, HIL-24 (FAULT) i HIL-25 (alarm krytyczny) pochodzą z obrazu testowego, a nie
  z obrazu wydania. Raport HIL musi to odnotować. Kod logiki awarii jest wspólny z obrazem wydania (różni się tylko
  wywołanie awarii).

## ADR-037 — Status sprzętu `HIL_VALIDATED` z raportów HIL (2026-12-13)
- Kontekst: `hw_status` był wpisany na stałe (`UNVERIFIED_HARDWARE`). Obraz `v0.4.0` zbudowano przed testami, więc po
  Promote panel dalej pokazuje „SPRZĘT NIEZWERYFIKOWANY”. Tego obrazu nie da się zmienić — raport i Promote dotyczą
  dokładnie jego sumy SHA-256.
- Decyzja właściciela: status opisuje płytkę, nie obraz. Przy konfiguracji builda `scripts/hil_status.py` szuka
  w `docs/hil-reports/` raportu `PASS` dla wersji nie nowszej niż budowana (bez sufiksu pre-release), który obejmuje
  wszystkie testy wymagane przez bramkę dla budowanej wersji (`check_hil_report.py`). Wtedy sterownik zgłasza
  `hw_status` `HIL_VALIDATED` i `hil_report` (np. `0.4.0`), panel i serwer pokazują zieloną odznakę „SPRZĘT
  ZWERYFIKOWANY (HIL 0.4.0)”. Nowe testy wymagane od wyższej wersji cofają status do `UNVERIFIED_HARDWARE`, dopóki
  nie przejdą. Obraz testowy (`BENCH_TEST`) i symulator (`SIMULATOR`) bez zmian.
- Konsekwencje: obraz `v0.4.0` zostaje z `UNVERIFIED_HARDWARE`; odznaka pojawi się od `v0.4.1`. Status nie zastępuje
  bramki wydania: każde wydanie jest pre-release, dopóki jego własny raport nie przejdzie Promote. Serwer odczytuje
  status także z `GET status` (sterownik bez MQTT nie wysyła `meta`).

## ADR-038 — Osobne wersje i wydania serwera i firmware w jednym repozytorium (2026-12-14)
- Kontekst: jeden plik `VERSION` i jeden tag `vX.Y.Z` obejmowały firmware i serwer. Poprawka samego serwera
  wymagała nowej wersji całości, czyli nowego obrazu firmware, który do raportu HIL i Promote ma status
  `UNVERIFIED_HARDWARE`. Właściciel chce wydawać serwer bez przebudowy firmware i bez procedury HIL. Podział repozytorium
  odrzucony: wspólne schematy `shared/protocol/`, test E2E serwera z symulatorem zbudowanym z kodu firmware, zmiany
  protokołu w jednym PR, jeden zestaw CI i reguł.
- Decyzja (właściciel: „zacznijmy od rozdzielenia wersjonowania serwera i firmware”; szczegóły przyjęte jako
  odwracalne wartości domyślne):
  - **Firmware** bez zmian: główny `VERSION`, tagi `vX.Y.Z[-pre]`, `release.yml`, bramka HIL, Promote, strona
    instalatora, `CHANGELOG.md`. Tagi `v*` zostają, bo opierają się na nich Promote, raporty HIL (`hw_status`),
    instalator i import obrazów w serwerze (także w serwerach już zainstalowanych). `release.yml` nie buduje już
    obrazu ani paczki serwera. Tytuł wydania: „GardenControl Firmware X”.
  - **Serwer:** własny `server/VERSION` (start `0.5.0-dev`; poprzednie wydania łączone kończą się na 0.4.3), tagi
    `server-vX.Y.Z[-pre]`, workflow `release-server.yml`: testy serwera (pytest, E2E z symulatorem z kodu tagu, UI),
    build obrazu z testem dymnym i skanem podatności, obraz `ghcr.io/<owner>/gardencontrol-server:<wersja>` z atestacją,
    paczka `gardencontrol-server-<wersja>.tar.gz` (`scripts/package_server_release.py`) i wydanie GitHub
    „GardenControl Server X”. Bez HIL: serwer nie zmienia sterownika bez jego zgody i nie omija jego zabezpieczeń
    (ADR-024). Wersja bez sufiksu jest od razu zwykłym wydaniem, z sufiksem (`-rc.1`) — pre-release. Wydanie serwera
    nigdy nie jest *Latest* (to oznaczenie należy do stabilnego firmware). Opublikowanego wydania serwera nie da się
    nadpisać (workflow odmawia przed wypchnięciem obrazu). Zmiany serwera trafiają do `server/CHANGELOG.md`.
  - Zgodność serwer ↔ sterownik nadal przez `proto` i `caps` (`docs/PROTOCOL.md`), nie przez numer wersji.
  - Obraz `edge` z `master` publikowany tylko przy zmianach serwera (obszar `docker` bez głównego `VERSION`).
  - Strona instalatora i Promote biorą tylko tagi `v*`; wydania serwera nie zajmują miejsca na liście instalatora.
- Konsekwencje: wydania `v0.2.0`…`v0.4.3` zostają łączone (zawierają paczkę serwera). Ponowne uruchomienie
  `release.yml` dla starego tagu nie zbuduje już obrazu serwera. Serwer z `master` zgłasza `0.5.0-dev` zamiast `0.4.3`.
  Każde wydanie wymaga własnego tagu; wydanie obu części to dwa tagi.

## ADR-039 — Lista wydań firmware w serwerze zamiast wpisywania tagu (2026-12-14)
- Kontekst: w Ustawienia → Firmware administrator wpisywał tag wydania ręcznie. Właściciel chce wybierać wersję
  z listy pobranej z repozytorium. ADR-034 dopuszczał połączenie wychodzące tylko po kliknięciu „Pobierz i sprawdź”.
- Decyzja:
  - `GET /api/firmware/releases` (tylko administrator) czyta `GET https://api.github.com/repos/<GC_RELEASES_REPO>/releases`
    (50 najnowszych, bez tokenu, odpowiedź do 4 MiB) i zwraca wydania, które da się zaimportować: tag firmware
    (`vX.Y.Z[-alpha|beta|rc.N]`, ta sama reguła co import), wersja od 0.4.0 (pierwsza z OTA), obraz sterownika
    i `SHA256SUMS` wśród zasobów, bez szkiców i wydań serwera (`server-v*`, ADR-038). Do UI trafiają tylko liczby
    i flagi (tag odbudowany z liczb, pre-release, data publikacji, „pobrane”), żaden tekst z GitHub.
  - Lista jest pobierana, gdy administrator otworzy kartę (inni użytkownicy jej nie wywołują), i trzymana w pamięci
    serwera 10 minut (błąd: 30 s). Przycisk odświeżania pyta GitHub najwyżej co 30 s. Limit API GitHub bez tokenu:
    60 zapytań na godzinę z jednego adresu; przekroczenie → `releases_rate_limited`.
  - Gdy listy nie da się pobrać, UI pokazuje błąd i pole na ręczny tag (poprzednie zachowanie). Import i jego
    weryfikacja (`SHA256SUMS`, wersja, znacznik obrazu) bez zmian.
- Konsekwencje: nowe połączenie wychodzące (`api.github.com`) przy otwarciu karty przez administratora, nie tylko po
  kliknięciu; serwer bez Internetu działa jak dotąd (ręczny tag, ręczne wgranie `.bin`). Przy okazji poprawiony błąd
  `ApiError`: szczegół `status` w błędzie (np. HTTP sterownika przy dodawaniu, GitHub przy imporcie) kończył się
  błędem 500 zamiast czytelnego kodu.

## ADR-040 — Ponowne uzbrojenie i wznowienie podlewania po zaniku zasilania (2026-12-14)
- Kontekst: po każdym restarcie sterownik był rozbrojony (ADR-013). RTC na płytce właściciela nie ma baterii, więc
  po zaniku zasilania harmonogram stał do ręcznego uzbrojenia (STATUS, sesja 15). Decyzja właściciela 2026-12-14:
  sterownik ma się po zaniku zasilania ponownie uzbrajać i dokańczać przerwane podlewanie; obie opcje domyślnie
  wyłączone, limit wznowienia 60 min.
- Decyzja (zastępuje ADR-013 w zakresie opcji; bez nich zachowanie jak dotąd):
  - Konfiguracja `power_loss`: `rearm`, `resume` (wymaga `rearm`), `resume_window_min` 5–240 (domyślnie 60).
    Sekcja tylko dla sesji hasłem (`kSessionOnlySections`), jak limity: token API (serwer) jej nie zmieni. Starsze
    konfiguracje bez sekcji = obie opcje wyłączone.
  - Silnik zapisuje rekord `pl_state` (NVS, przez zadanie serwisowe, jak `sched_fired`): tryb, rewizja konfiguracji,
    przerwana sekcja z czasem podlewania (punkt kontrolny co 30 s i przy każdej zmianie przebiegu), kolejka,
    liczba wznowień, czas zapisu. Rekord jest zapisywany zawsze; opcje decydują tylko o tym, co się z nim stanie.
  - Uzbrojenie tylko po resecie `poweron` lub `brownout` (ESP32-S3 zgłasza też przycisk RESET/EN jako `poweron` —
    nie da się ich odróżnić), tylko do trybu sprzed resetu (`auto` lub `manual`; nie `service`, nie po FAULT,
    nie gdy był rozbrojony), tylko przy tej samej rewizji konfiguracji wczytanej z pamięci. Panika, watchdog,
    restart programowy (panel, aktualizacja), reset USB: rozbrojony jak dotąd. Uzbrojenie czeka na ustabilizowane
    wejścia (do 12 s) i przechodzi te same warunki co ręczne (brak FAULT i blokujących alarmów, wejście STOP
    zwolnione, wyjścia potwierdzone OFF). Samo uzbrojenie niczego nie włącza; zaległe starty z harmonogramu nie są
    nadrabiane (ADR-009 bez zmian).
  - Wznowienie: pozostały czas przerwanej sekcji (najwyżej 30 s nadmiaru względem planu przez punkt kontrolny; reszta
    krótsza niż 10 s pomijana) i dalsze kroki z kolejki, jako nowy przebieg z tym samym źródłem (harmonogram, panel…).
    Warunek: znany czas i opóźnienie od punktu kontrolnego ≤ `resume_window_min`. Bez czasu (RTC bez baterii, przed
    SNTP) wznowienie czeka; po upływie okna od startu przepada (`time_unknown`). Przepada też po STOP, rozbrojeniu,
    FAULT, zmianie konfiguracji, gdy coś już podlewa, przy deszczu dla przebiegu z harmonogramu, przy limicie cyklu
    i po trzech wznowieniach tego samego przebiegu (pętla resetów, np. brownout przy włączaniu przekaźnika).
    Kolejny zanik zasilania w trakcie oczekiwania nie gubi przebiegu ani nie przesuwa terminu.
  - Historia: przerwana sekcja dostaje przy starcie zdarzenie `zone_stopped`/`interrupted` (przyczyna resetu,
    czas z punktu kontrolnego), program `program_finished`/`interrupted` — także przy wyłączonych opcjach (uwaga
    z HIL-20). Decyzje jako `info`: `power_rearmed`, `power_rearm_skipped`, `power_resumed` (opóźnienie w s),
    `power_resume_skipped` (przyczyna). `GET status` → `boot.rearm_pending`, `boot.resume_pending`, `boot.resume_until`.
- Konsekwencje: zmiana polityki z SAFETY.md wymaga walidacji na płytce — nowy test HIL-28, wymagany od 0.5.0.
  Rozbrojenie dociera do flash w ciągu około 100 ms; zanik zasilania w tym oknie może przywrócić poprzedni tryb.
  Przycisk RESET działa jak zanik zasilania, do zatrzymania służy STOP (rozbrojenie jest zapisywane). Niezależne
  odcięcie zasilania zaworów (ADR-031) pozostaje obowiązkowe.

## ADR-041 — Szybki test sekcji w trybie serwisowym (2026-12-14)
- Status: przyjęte; decyzje szczegółowe potwierdzone przez właściciela 2026-12-15.
- Kontekst: sprawdzenie przekaźników i elektrozaworów wymagało ręcznego startu każdej sekcji z osobno ustawionym
  czasem. Prośba właściciela 2026-12-14: jeden przycisk, każda sekcja po 10 s, bez przerwy między przełączeniami.
- Decyzja:
  - Polecenie `POST service/test` (`duration_s` 1–`limits.service_max_s`, domyślnie 10) i `POST service/test/stop`.
    Tylko w trybie `service`, gdy nic nie podlewa i nie czeka w kolejce, przy zwolnionym wejściu STOP, ze znanym
    stanem i sprawnym odczytem wyjść sekcji. Sterownik kolejkuje wszystkie włączone sekcje w kolejności konfiguracji,
    każdą na `min(duration_s, max_s sekcji)`; sekcje wyłączone są pomijane. Obowiązuje limit cyklu.
  - Między sekcjami testu nie ma przerwy `limits.gap_s` (prośba właściciela). Break-before-make zostaje: kolejna
    sekcja włącza się dopiero po zapisie OFF poprzedniej potwierdzonym odczytem rejestru (przy wyjściach
    asynchronicznych — po potwierdzeniu sterownika), nadal najwyżej jedna sekcja naraz. Zawór główny jak zwykle:
    otwiera się przed pierwszą sekcją, zostaje otwarty między sekcjami testu i zamyka po ostatniej.
  - Test kończy STOP (rozbraja) albo `service/test/stop` (tryb serwisowy zostaje). Zdarzenia `info`
    `service_test_started` (liczba sekcji, czas) i `service_test_finished` (`completed` albo `stopped`);
    `GET status` → `service_test` (`total`, `done`, `duration_s`) albo `null`.
  - Przekaźniki bez przypisanej sekcji nie są testowane: firmware sterownika włącza tylko jawnie przypisane wyjścia
    (SAFETY.md). Do nich służy obraz commissioning.
- Konsekwencje: test z wodą otwiera po kolei wszystkie włączone sekcje — obowiązują zasady próby z wodą (SAFETY.md).
  Zachowanie przekaźników przy przełączaniu bez przerwy na płytce: HIL-29 pass (2026-12-17).

## ADR-042 — Cycle & Soak z przeplataniem sekcji (2026-12-14)
- Status: przyjęte; decyzje szczegółowe potwierdzone przez właściciela 2026-12-15.
- Kontekst: P1 (REQUIREMENTS) przewiduje Cycle & Soak — podlewanie w krótszych cyklach z przerwą na wsiąkanie, aby
  woda nie spływała. Prośba właściciela 2026-12-14: z możliwością przeplatania sekcji.
- Decyzja:
  - Sekcja: `cycle_s` (0 = wyłączone, inaczej 60–`max_s`) i `soak_s` (minimalne wsiąkanie, 60–14400 przy włączonym
    `cycle_s`). Program: `interleave` (domyślnie `true`). Starsze konfiguracje bez pól = bez Cycle & Soak.
  - Dotyczy przebiegów programów (z harmonogramu i ręcznego startu programu). Ręczny start sekcji i test serwisowy
    podlewają bez podziału — czas podaje użytkownik.
  - Czas kroku po korekcie procentowej jest dzielony na `ceil(czas / cycle_s)` równych cykli (różnica najwyżej 1 s).
    Każdy cykl to osobna pozycja kolejki; przebieg programu mieści się w kolejce (32 pozycje — walidacja
    `too_many_cycles`).
  - Wybór następnego cyklu dotyczy tylko przebiegu na początku kolejki (przebiegi się nie mieszają). Bez przeplatania:
    kroki po kolei, kolejny cykl sekcji czeka do końca wsiąkania. Z przeplataniem: pierwsza w kolejności pozycja,
    której sekcja skończyła wsiąkanie; cykle jednej sekcji zachowują kolejność. Wsiąkanie liczone zegarem
    monotonicznym od końca poprzedniego cyklu tej sekcji (to minimum, może trwać dłużej).
  - Gdy nic nie może podlewać, zawór główny się zamyka (`lag_s`), a sterownik przechodzi w nową fazę `soak` —
    okres pracy (limit cyklu) kończy się i liczy od nowa przy następnym cyklu. Walidacja programu liczy jak dotąd
    sumę podlewania z przerwami między wszystkimi cyklami i zaworem głównym (wsiąkanie nie zmniejsza budżetu).
  - Po zaniku zasilania (ADR-040) cykle są wznawiane; sekcje z pozostałymi cyklami czekają pełne wsiąkanie od
    wznowienia.
- Konsekwencje: nowa wartość `phase` = `soak` w REST, MQTT i schemacie `state`; serwer pokazuje ją jako fazę.
  Przebieg programu trwa dłużej niż suma kroków; dioda pokazuje podlewanie (przebieg w toku) także w czasie
  wsiąkania.

## ADR-043 — Liczniki eksploatacyjne przekaźników i zaworów (2026-12-14)
- Status: przyjęte; decyzje szczegółowe potwierdzone przez właściciela 2026-12-15.
- Kontekst: prośba właściciela 2026-12-14 — liczniki eksploatacyjne przekaźników i elektrozaworów (zużycie styków,
  planowanie wymiany).
- Decyzja:
  - `SafeOutputs` zgłasza każde załączenie i wyłączenie przypisanego wyjścia (obserwator w wątku silnika). Liczone:
    wyjście (przekaźnik) — załączenia i czas pracy; sekcja (zawór) — otwarcia i czas pracy; zawór główny osobno.
    Czas dopisywany przy wyjściu ze stanu ON (także do UNKNOWN). Każdy licznik ma datę początku (pierwszy znany czas
    albo zerowanie).
  - Zapis w NVS (`op_counters`) przez zadanie serwisowe, najwyżej raz na 60 s po zmianie. Przy zaniku zasilania może
    przepaść do 60 s zmian i czas pracy sekcji podlewającej w tej chwili.
  - `GET usage`; `POST usage/reset` (cel `all`, `output`, `zone`, `master`) tylko sesją hasłem.
  - To liczba poleceń firmware, nie pomiar styków ani przepływu. Obraz commissioning nie liczy.
- Konsekwencje: bez progów zużycia i alarmów (backlog P2). Liczniki nie wpływają na sterowanie.

## ADR-044 — Kolejka esp-mqtt: krótszy odczyt, zgłaszanie utraconych wiadomości, odświeżanie stanów (2026-12-15)
- Kontekst: 2026-12-15 serwer pokazywał program jako „pracuje”, choć sterownik (0.5.0-rc.1) był bezczynny, a w
  historii był `program_finished`. W bazie serwera każde zdarzenie programu dotarło przez MQTT 25–30 s po czasie
  sterownika, część tylko przez REST (`history?since=`). Przyczyna w esp-mqtt (ESP-IDF 5.5.6, `mqtt_client.c`):
  zadanie klienta wysyła z outboxu jedną wiadomość na przebieg pętli i czeka na dane z brokera do
  `MQTT_POLL_READ_TIMEOUT_MS` (domyślnie 1000 ms). Wiadomości QoS 0 nie wywołują odpowiedzi brokera, więc
  sterownik wysyłał około jednej na sekundę, a w trakcie podlewania mostek publikuje `B/state` i stan aktywnej
  sekcji co sekundę. Outbox rósł, a wiadomości starsze niż `OUTBOX_EXPIRED_TIMEOUT_MS` (30 s) esp-mqtt usuwa bez
  zgłoszenia. Mostek uznawał przekazaną wiadomość za wysłaną i publikuje stany sekcji i programów tylko po zmianie,
  więc utracone `{"running":false}` zostało na brokerze (retained) do następnej zmiany.
- Decyzja:
  - `sdkconfig.defaults`: `CONFIG_MQTT_USE_CUSTOM_CONFIG=y` (pozostałe opcje z wartościami domyślnymi, takimi jak
    bez niej), `CONFIG_MQTT_POLL_READ_TIMEOUT_MS=20` — kolejka opróżnia się kilkadziesiąt razy szybciej, zadanie
    klienta budzi się co 20 ms (priorytet 4, poniżej silnika). `CONFIG_MQTT_REPORT_DELETED_MESSAGES=y`.
  - `MQTT_EVENT_DELETED` → licznik `mqtt.outbox_deleted` w diagnostyce i `MqttBridge::on_publish_lost()`: przy
    następnym cyklu, najwyżej raz na 10 s, ponownie `B/state`, `B/meta` i stany wszystkich sekcji i programów.
  - Stany sekcji i programów są wysyłane ponownie co 5 min także bez zmiany (`kStateRefreshMs`), więc każda utracona
    wartość retained naprawia się sama, niezależnie od przyczyny.
  - Zdarzenia `B/event` bez zmian: utracone serwer uzupełnia przez REST po wykryciu luki numeracji.
- Konsekwencje: kilkanaście dodatkowych wiadomości co 5 min. Poprawka obejmuje biblioteki z ESP-IDF; zachowanie na
  płytce do potwierdzenia w HIL-31 (UNVERIFIED_HARDWARE). Wcześniejszy wynik HIL-16 (`outbox_full`, `publish_failures`
  przy burzy zdarzeń) był objawem tej samej wolnej kolejki.

## ADR-045 — Przycisk uzbrojenia na wejściu cyfrowym i osobny kolor diody dla każdego trybu (2026-12-16)
- Kontekst: prośba właściciela 2026-12-16 — uzbrojenie sterownika przyciskiem, tak jak STOP, z potwierdzeniem diodą
  i brzęczykiem, oraz stan sterownika czytelny bez telefonu i komputera. Dotąd dioda pokazywała tryby rozbrojony,
  ręczny i serwis jednym kolorem (żółty, `standby`).
- Decyzja, przycisk:
  - Nowa funkcja wejścia `arm` (obok `rain` i `stop`), ta sama sekcja `inputs` chroniona przed tokenem API. Uzbraja
    zawsze do trybu automatycznego: tryb ręczny i serwis wymagają panelu, więc przy samym sterowniku nic nie dają.
  - Przytrzymanie 1 s (`Controller::kArmHoldMs`, po filtrze wejścia), bo uzbrojenie ma być świadome (SAFETY.md),
    a krótki impuls (dotknięcie, zakłócenie na długim przewodzie) nie może włączyć harmonogramu. STOP działa nadal
    od razu po filtrze.
  - Te same warunki co uzbrojenie z panelu (`set_mode`). Tylko świeże wciśnięcie: zmiana ze znanego stanu zwolnionego,
    jedna próba na wciśnięcie. STOP, zmiana konfiguracji i błąd odczytu anulują przytrzymanie.
  - Tylko styk NO (`arm_requires_no`): przy NC przerwany przewód wyglądałby jak wciśnięcie. Dla STOP jest odwrotnie —
    tam przerwany przewód NC zatrzymuje pracę.
  - Przycisk nie rozbraja przy drugim wciśnięciu i nie potwierdza alarmów. Rozbraja STOP.
- Decyzja, sygnalizacja (ADR-030 bez zmian: tylko informacyjna, poza ścieżką bezpieczeństwa):
  - Kolory trybów co 60° na kole barw: rozbrojony żółty, ręczny fioletowy (`#ff00ff`), serwis turkusowy (`#00ffff`),
    automat zielony, podlewanie niebieski (`#0000ff`, dotąd `#0050ff` — za blisko turkusowego). Czerwony zostaje
    wspólny dla „podejdź i sprawdź”, rozróżniany miganiem: ostrzeżenie wolno, awaria szybko, STOP ciągły 2 s.
  - `standby` w `GET status` zastąpiły `disarmed`, `manual_idle`, `service_idle`. Pole czyta tylko panel sterownika,
    wgrywany razem z firmware; serwer i MQTT go nie używają.
  - Wynik przycisku przez 2 s: `armed` (zielona, szybkie miganie; dźwięk krótki i długi) albo `arm_refused` (czerwona,
    szybkie miganie; dwa długie). Także w ciszy nocnej, bo ktoś stoi przy sterowniku. Wyłącznik `signals.beep_arm`.
    Uzbrojenie z panelu lub MQTT nie ma tego sygnału — widać zmianę koloru.
- Konsekwencje: ostrzeżenie i podlewanie zasłaniają kolor trybu (priorytety bez zmian). Konfiguracji z funkcją `arm`
  nie przyjmie firmware do 0.5.0-rc.3 włącznie: po powrocie do takiej wersji sterownik wystartuje rozbrojony
  z konfiguracją domyślną (bez sekcji, programów i MQTT), a zapis w panelu nadpisze poprzednią. Przed cofnięciem
  wersji ustaw funkcję wejścia na „brak”. Kolory i przycisk na płytce: HIL-32
  (UNVERIFIED_HARDWARE).

## ADR-046 — Przerwy w zapisie flash podczas aktualizacji firmware (2026-12-16)
- Kontekst: aktualizacja z 0.5.0-rc.3 do rc.4 cztery razy skończyła się resetem `task_wdt` po około 5 s (trzy razy
  z serwera, raz z panelu). Minutę później, po wyłączeniu MQTT, ten sam obraz tą samą drogą (panel) przeszedł w 9 s.
  Wcześniejsze aktualizacje, odbierane przez firmware do 0.5.0-rc.1, też trwały 9 s i się udawały. Konfiguracja builda
  rc.3 różni się od rc.1 tylko opcjami MQTT z ADR-044 (`CONFIG_MQTT_POLL_READ_TIMEOUT_MS` 20 zamiast 1000).
- Przyczyna (wniosek z kodu i powyższego porównania, bez odczytu zrzutu awarii): każde kasowanie i zapis flash
  zatrzymuje oba rdzenie (`spi_flash_disable_interrupts_caches_and_other_cpu`), a kasowanie pojedynczego sektora nie
  oddaje procesora. Odbiornik zapisywał obraz bez przerw, około 30 ms na sektor 4 KB, więc między operacjami zostawały
  krótkie luki. Częstsze budzenie zadania MQTT wypełniło je razem z pozostałymi zadaniami okresowymi, zadanie
  bezczynności nie dostawało czasu i po 5 s watchdog resetował układ. Zapas był mały już wcześniej.
- Decyzja: odbiornik (`ApiRouter::ota_upload`) najrzadziej co 100 ms robi przerwę 20 ms (`OtaWriter::pause`, na
  urządzeniu `vTaskDelay`). Nie zmieniamy opcji MQTT ani nie wyłączamy watchdoga: pierwsze przywróciłoby opóźnienia
  z ADR-044, drugie ukryłoby prawdziwe zawieszenia.
- Konsekwencje: wysyłanie dłuższe o około 2 s. Poprawka działa w firmware, który **odbiera** obraz: aktualizacja
  z 0.5.0-rc.3 i rc.4 wymaga jeszcze wyłączenia MQTT na czas wysyłania. Nieudana próba nie uszkadza działającej wersji,
  ale sterownik startuje po niej rozbrojony. Test hosta sprawdza najdłuższy ciąg zapisów; zachowanie na płytce: HIL-33
  (UNVERIFIED_HARDWARE).

## ADR-047 — Reguły dni podlewania i okres w roku (2026-12-17)
- Kontekst: decyzja właściciela 2026-12-17 — przed stabilnym 0.5.0 dodać bogatszy harmonogram. Dotąd program
  startował tylko w wybrane dni tygodnia, przez cały rok.
- Decyzja:
  - Pole programu `day_rule`: `weekdays` (domyślnie), `interval` (co `interval_days` = 2–30 dni od `interval_start`),
    `odd`, `even` (dzień miesiąca). Reguły się wykluczają: połączenie „co 3 dni” z dniami tygodnia dawałoby po cichu
    rzadsze podlewanie, niż sugeruje ustawienie.
  - Odstęp liczy się od daty, nie od ostatniego podlewania: rytm nie zależy od restartów, pominięć i ręcznych
    startów, a najbliższy termin da się policzyć z samej konfiguracji (tak liczy go też kalendarz serwera).
  - Po 31. dniu następuje 1., więc `odd` daje wtedy dwa dni z rzędu. Bez wyjątku, panel to opisuje.
  - `season_from`/`season_to` (`MM-DD`, oba końce włącznie, co roku): harmonogram działa tylko w tym okresie; początek
    późniejszy niż koniec oznacza okres przez Nowy Rok. Oba puste = cały rok. Start ręczny działa zawsze.
  - Decyduje lokalna data planowanego startu. Reszta bez zmian: brak nadrabiania, deduplikacja, DST (ADR-009).
  - `next_run` szuka do 366 dni naprzód (dotąd 8), poza okresem przeskakuje od razu do jego początku.
- Konsekwencje: `schema_version` bez zmian, brak pól = dotychczasowe zachowanie. Firmware do 0.5.0-rc.5 ignoruje nowe
  pola: po powrocie do takiej wersji program startuje według zapisanych dni tygodnia, przez cały rok. Testy:
  `tests/test_schedule_rules.cpp`, `test_misc.py` (te same przypadki w kalendarzu serwera).

## ADR-048 — Korekta miesięczna i korekta sekcji (2026-12-17)
- Kontekst: decyzja właściciela 2026-12-17, jak ADR-047. Dotąd był jeden procent (`adjust_pct`) dla całej
  konfiguracji, zmieniany ręcznie.
- Decyzja:
  - `adjust_monthly` `{enabled,pct[12]}` (domyślnie wyłączone) i `zones[].adjust_pct` (domyślnie 100), każda 0–200%.
    Korekty mnożą się: globalna × miesiąc × sekcja. Globalna zostaje szybkim pokrętłem (susza, propozycja pogodowa
    serwera), tabela opisuje typowy rok, sekcja — różnice w ogrodzie.
  - Jedno zaokrąglenie na końcu, potem ograniczenie do `max_s` sekcji. Żadna korekta nie omija limitów.
  - Liczy się lokalny miesiąc startu przebiegu, dla całego przebiegu. Bez zegara (ręczny start programu) miesiąc = 100%
    i wpis `adjust_month_unknown` w historii.
  - Tylko programy; ręczny start sekcji i szybki test podlewają podany czas, jak dotąd.
  - Walidacja limitu cyklu i liczby cykli liczy miesiąc z najwyższym procentem: program, który przechodzi walidację
    w grudniu, nie może zostać pominięty w lipcu. Okres programu (ADR-047) nie zawęża miesięcy, bo program można
    uruchomić ręcznie o każdej porze roku.
- Konsekwencje: `step_skipped_adjust` i `step_clamped_max` podają w `detail` korektę łączną. Firmware do 0.5.0-rc.5
  ignoruje nowe pola (zostaje korekta globalna). Testy: `tests/test_adjust.cpp`, `test_misc.py`.

## ADR-049 — Panel sterownika w stylu serwera, bez jego technologii (2026-12-17)
- Kontekst: właściciel chce, żeby panel sterownika wyglądał podobnie do GardenControl Server, jeszcze w 0.5.0, ale bez
  statystyk i innych funkcji serwera.
- Decyzja:
  - Wspólny jest wygląd (kolory, kształty, ikony, sposób zapisu czasu), nie kod. Panel zostaje zwykłym HTML/CSS/JS bez
    zależności i bez etapu budowania: ma działać także wtedy, gdy serwer i Internet nie działają.
  - Wzorcem kolorów jest `server/frontend/src/index.css`; `web/app.css` ma je przeliczone na hex/rgb, bo starsze
    telefony nie znają `oklch`. Zmiana kolorów serwera wymaga ręcznej zmiany w panelu.
  - Czcionka systemowa: czcionka serwera ważyłaby więcej niż cały panel. Ikony to kontury Lucide wpisane w `web/app.js`
    (licencja w `third_party/lucide/LICENSE`, w wydaniu `THIRD_PARTY_NOTICES.md`).
  - Nie przenosimy funkcji serwera: statystyk, mapy, wykresów, kalendarza.
- Odrzucone: wbudowanie interfejsu serwera (React, ponad 300 KB po kompresji). Zmieściłby się w partycji, ale panel
  awaryjny ma być mały i prosty.
- Konsekwencje: pliki panelu po kompresji 36 → 41 KB, obraz większy o tyle samo. Liczba i częstotliwość zapytań do
  sterownika bez zmian.

## ADR-050 — HIL-28: impuls przekaźnika po spadku napięcia jako przyjęte ograniczenie, zmieniony zakres prób (2026-12-17)
- Kontekst: w próbie 8 (`brownout`) przekaźniki pracujące przed spadkiem włączyły się na chwilę przy powrocie napięcia,
  zanim firmware wyłączył wyjścia; inne się nie włączyły (obserwacja właściciela, czasu nie zmierzono). HIL-28 wymagał,
  żeby przekaźniki nie klikały przy starcie. Prawdopodobna przyczyna jest ta sama co w ADR-031: TCA9554 nie ma linii
  resetu i przy płytkim spadku pamięta ostatnie polecenie.
- Decyzja właściciela:
  - HIL-28 dostaje `PASS` z opisanym ograniczeniem. Warunek: niezależne odcięcie zasilania zaworów (ADR-031), które
    i tak jest wymagane przed podłączeniem zaworów. Ograniczenie opisane w `SAFETY.md`.
  - Próba 3 (przycisk RESET) pominięta w 0.5.0: płytka jest w obudowie, a firmware widzi RESET jako `poweron`, tak jak
    zanik zasilania z próby 1.
  - Próba 4 (restart z panelu w trakcie sekcji) usunięta: panel nie ma przycisku restartu, a aktualizacja wymaga
    rozbrojenia. Brak uzbrojenia po `sw` sprawdza `tests/test_power_loss.cpp`.
- Konsekwencje: impuls występuje także przy wyłączonym wznawianiu. Raport HIL i noty wydania 0.5.0 muszą wymienić to
  ograniczenie. Tekst panelu „Po restarcie z panelu…” w sekcji „Po zaniku zasilania” do poprawy po 0.5.0.

## ADR-051 — Raport HIL wersji próbnej ustala status sprzętu wydania stabilnego (2026-12-19)
- Kontekst: status sprzętu wpisuje się w obraz przy buildzie (ADR-037), a raport wydania powstaje dopiero po sprawdzeniu
  tego obrazu. Przy nowych wymaganych testach stabilny obraz pokazywałby więc „SPRZĘT NIEZWERYFIKOWANY” na zawsze, jak
  0.4.0, choć testy przeszły na wersjach próbnych. `scripts/hil_status.py` pomijał raporty wersji z sufiksem.
- Decyzja właściciela: raport wersji próbnej (np. `0.5.0-rc.7.json`) liczy się do statusu sprzętu na tych samych zasadach:
  `PASS` i wszystkie testy wymagane dla budowanej wersji. Przy tej samej wersji raport końcowy ma pierwszeństwo przed
  raportem wersji próbnej.
- Konsekwencje: obraz 0.5.0 zgłasza `HIL_VALIDATED` i `hil_report` `0.5.0-rc.7`. Bramka bez zmian: 0.5.0 zostaje
  *pre-release* do własnego raportu z sumami SHA-256 swoich obrazów i Promote. Raport wersji próbnej nie służy do Promote
  tej wersji.

## ADR-052 — RS485: magistrala tylko do odczytu, wykrywanie modułów i zakładka w panelu (2026-12-19)
- Kontekst: właściciel chce czujnik ciśnienia 4–20 mA przez moduł wejść analogowych RS485 (Waveshare 25821), a najpierw
  samą obsługę RS485 z osobną zakładką: wykrywanie modułów i ich konfiguracja. Dotychczasowy kod Modbus dotyczył modułu
  przekaźników, był wyłączony przy kompilacji i poza zakresem wersji stabilnej (ADR-023, ADR-035).
- Decyzja:
  - `gc::Rs485Manager` w rdzeniu jest jedynym właścicielem magistrali. Odpytuje skonfigurowane moduły co 1 s (nieobecne
    co 5 s) i na żądanie szuka urządzeń. Wysyła wyłącznie odczyty FC03 i FC04; nie ma w nim drogi do zapisu.
  - Osobne zadanie `gc_rs485` (priorytet 4, stos 4 KB), tworzone dopiero przy pierwszym włączeniu magistrali. Silnik nie
    czeka na magistralę i nie korzysta z jej danych: awaria RS485 nie wpływa na podlewanie ani na STOP.
  - Ustawienia w konfiguracji sterownika (`rs485`: włączenie, prędkość, parzystość, lista modułów), domyślnie wyłączone,
    działają bez restartu. Sekcja chroniona: zmiana tylko z sesji hasła, nie tokenem API.
  - Wyszukiwanie tylko na żądanie. Sprawdza adresy po kolei, w przerwach nadal odpytuje moduły z listy. Obecność dowodzi
    każda poprawna odpowiedź, także wyjątek Modbus; typ modułu rozpoznawany po rejestrach wejść i zakresów.
  - Echo własnej ramki jest wykrywane przy odczytach i pomijane; opcja `CONFIG_GC_RS485_ECHO` usunięta.
  - Blokada modułów przekaźników bez zmian: `CONFIG_GC_MODBUS_ENABLE` zostaje wyłączone, bramka nadal wymaga dla niego
    HIL-13. Gdy jest włączone, port należy do monitora przekaźników, a `GET rs485` zwraca `501`.
- Nie teraz: zapis adresu i zakresów w module, czujnik (skalowanie, historia, alarm), dane w MQTT i w serwerze. Zapisy do
  modułu mają sens dopiero, gdy odczyt na płytce jest potwierdzony.
- Konsekwencje: RS485 jest w obrazach wydania od 0.6.0, więc wersja stabilna wymaga HIL-34. Starsze konfiguracje
  wczytują się z wyłączoną magistralą.

## ADR-053 — Deszcz przerywa trwający program z harmonogramu (2026-12-19)
- Kontekst: wejście deszczu blokowało tylko start z harmonogramu. Program, który już ruszył, podlewał w deszczu do końca,
  a z Cycle & Soak trwa to godzinami. Zwykłe czujniki deszczu odcinają zawory od razu, a po zaniku zasilania sterownik
  i tak nie wznawia takiego programu, gdy pada (ADR-040). Zachowanie uzgodnione z właścicielem 2026-12-17.
- Decyzja:
  - Wejście z funkcją `rain` aktywne bez przerwy przez `rain.delay_s` (domyślnie 60 s, zakres 10–600) kończy wszystkie
    przebiegi z harmonogramu: trwający i czekające w kolejce. Krótsze zadziałania się nie sumują, bo czujnik może ochlapać
    zraszacz.
  - To normalny koniec, nie STOP: najpierw zamyka się sekcja, potem zawór główny po swoim opóźnieniu. Tryb zostaje, alarmu
    nie ma, w historii `zone_stopped` i `program_finished` z kodem `rain`. Przebieg nie jest wznawiany.
  - Uruchomione ręcznie (panel, API, MQTT) sekcje i programy ignorują deszcz, tak jak ich start. Ręczna sekcja czekająca
    za przerwanym programem rusza.
  - Nieczytelny czujnik nie przerywa podlewania i zeruje odliczanie: brak odczytu nie dowodzi deszczu, a program ma własne
    limity czasu. Startu z harmonogramu nadal nie dopuszcza (`rain_unknown`).
  - Ustawienie `rain.interrupt` jest domyślnie włączone, także po aktualizacji ze starszej wersji (decyzja właściciela).
    Sekcja `rain` jest chroniona jak wejścia: zmiana tylko z sesji hasła.
- Odrzucone: wstrzymanie i dokończenie po deszczu (podlewanie mokrej ziemi), dłuższy filtr wejścia zamiast osobnego czasu
  (opóźniałby też blokadę startu, a jego zakres kończy się na 10 s).
- Konsekwencje: po aktualizacji program z harmonogramu może się skończyć wcześniej niż dotąd, jeśli skonfigurowano czujnik
  deszczu. Nowy HIL-35, wymagany od 0.6.0. Opcja „ignoruj deszcz” dla sekcji pozostaje w backlogu.

## ADR-054 — Czujnik ciśnienia 4–20 mA na module RS485 (2026-12-19)
- Kontekst: moduł Waveshare 25821 właściciela jest wykrywany i czyta czujnik ciśnienia 0–16 bar (3,98 mA bez ciśnienia).
  Panel pokazywał tylko miliampery. Cel właściciela: kalibracja sekcji, wykrywanie wycieków i zabrudzenia filtra.
- Decyzja:
  - Osobna lista `sensors` w konfiguracji (najwyżej 8): moduł, wejście, ciśnienie przy 4 i 20 mA, korekta. Moduł opisuje
    sprzęt na magistrali, czujnik to, co jest do niego podłączone; później dojdą inne rodzaje i źródła.
  - Przeliczanie w rdzeniu (`gc::read_sensor`), bez stanu, przy odczycie API. Liczby całkowite w milibarach, panel pokazuje
    bary. Silnik nadal nie korzysta z magistrali: czujnik nie uruchamia ani nie zatrzymuje podlewania.
  - Wejście modułu zostaje na 0–20 mA. Dzięki temu nie trzeba nic zapisywać w module (ADR-052), a przerwany przewód widać
    jako prąd poniżej 3,6 mA (granica według NAMUR NE 43).
  - Przy przerwie, końcu zakresu (20 mA, więcej moduł nie pokaże), złym zakresie i braku modułu nie ma wartości ciśnienia,
    jest przyczyna. Odczyt minimalnie poniżej 4 mA to dolna granica zakresu, nie ciśnienie ujemne.
  - Korekta zera jednym przyciskiem w panelu, najwyżej ±1 bar, zapisywana w konfiguracji sterownika.
- Odrzucone: zakres 4–20 mA w module (wymaga zapisu, a producent nie opisuje, co wtedy widać przy przerwie); uśrednianie
  (rozdzielczość to ok. 5 mbar, a wygładzanie ukryłoby szybkie zmiany przy otwieraniu zaworu).
- Nie teraz: historia ciśnienia z pracującą sekcją, alarmy, MQTT/Home Assistant i serwer.
- Konsekwencje: nowy HIL-36, wymagany od 0.6.0. Starsze konfiguracje wczytują się bez czujników.

## ADR-055 — Ciśnienie w serwerze: odczyt przez REST, zapis co minutę z pracującą sekcją (2026-12-19)
- Kontekst: właściciel chce historii i wykresów ciśnienia. Cel: kalibracja sekcji, wycieki, zabrudzenie filtra, więc liczy
  się ciśnienie przy każdej sekcji z osobna i przy zamkniętych zaworach.
- Decyzja:
  - Źródłem jest `GET status` sterownika. Ten sam dokument podaje ciśnienie i pracującą sekcję, więc przypisanie jest
    pewne. Sterownik z czujnikami jest odpytywany co 5 s także przy działającym MQTT, tak często jak dotąd bez MQTT;
    podczas wysyłania firmware co 60 s.
  - Tabela `sensor_minutes` (schemat bazy 3): suma, liczba, minimum i maksimum na minutę i sekcję, 0 = nic nie podlewa.
    Ok. 0,5 mln wierszy na czujnik rocznie, trzymane 400 dni, żeby porównać te same miesiące.
  - Minuty bez odczytu nie istnieją: wykres ma przerwę, nic nie jest uzupełniane ani interpolowane. Odczyt starszy niż 15 s
    i każdy stan inny niż `ok` nie jest zapisywany.
  - Wykres pokazuje jedną miarę; podlewanie to zacieniowane okresy, wartości według sekcji są w tabeli.
- Odrzucone na teraz: publikacja w MQTT (wymaga zmian w firmware i protokole; potrzebna dopiero dla Home Assistant);
  historia w sterowniku (pamięć flash jest potrzebna zdarzeniom); osobna baza szeregów czasowych.
- Konsekwencje: historia powstaje tylko, gdy serwer działa i ma REST. Baza w schemacie 3 nie otworzy się w starszym serwerze:
  przed aktualizacją potrzebna kopia bazy. Alarmy i wykrywanie wycieków: osobna decyzja, gdy będą dane z instalacji.

## ADR-056 — Sterownik sam nadaje adresy modułom RS485 (2026-12-19)
- Kontekst: każdy nowy moduł Waveshare ma adres 1, więc drugi nowy moduł zderzyłby się z pierwszym. Propozycja właściciela:
  przy dodawaniu sterownik od razu zmienia adres na wolny i go zapisuje. Odczyt na płytce jest potwierdzony, czyli warunek
  zapisu z ADR-052 jest spełniony.
- Decyzja:
  - „Dodaj” przy module z adresem 1 przenosi go na najniższy wolny adres od 2 i zapisuje w konfiguracji jednym kliknięciem.
    Moduł z innym adresem jest dodawany bez zmiany. Adres 1 nigdy nie jest przydzielany, zostaje wolny dla nowych modułów.
  - Moduł, który już jest na liście pod adresem 1, ma przycisk „Nadaj wolny adres”; jego czujniki przechodzą razem z nim.
  - Zmiana to jeden zapis FC06 do rejestru `0x4000`, wysłany pod dotychczasowy adres, nigdy rozgłoszeniowo i bez
    ponawiania. Wcześniej pięć odczytów wejść, odczyt zakresów i adresu: zapis idzie tylko do jednoznacznie rozpoznanego
    modułu wejść analogowych. Adres jest wolny, gdy nie ma go na liście i dwa razy nikt na nim nie odpowiada.
  - Sukcesem jest dopiero odczyt adresu spod nowego numeru (do 3 s), a nie odpowiedź na zapis. Konfiguracja zmienia się
    po tym potwierdzeniu. Gdy przeglądarka zniknie między tymi krokami, moduł znajdzie wyszukiwanie.
  - `POST rs485/assign` tylko z sesji hasła i nie w trakcie podlewania, bo nie dałoby się wtedy zapisać konfiguracji.
- Ograniczenie: dwa nowe moduły podłączone naraz mogą odpowiadać identycznie i razem dostać ten sam adres. Różne odczyty
  wykrywa kontrola przed zapisem (`address_conflict`), jednakowych nie da się odróżnić. Dlatego nowe moduły podłącza się po
  jednym; mówi o tym panel.
- Odrzucone: adres rozgłoszeniowy z przykładu producenta (zmieniłby wszystkie moduły na magistrali); samoczynna zmiana
  adresu bez kliknięcia (sterownik nie wie, czy moduł jest jego); zmiana prędkości i zakresów wejść (niepotrzebna).
- Konsekwencje: zastępuje w ADR-052 zasadę „tylko odczyt”: odpytywanie i wyszukiwanie nadal niczego nie zapisują. HIL-34 ma
  nowe punkty 8 i 9.

## ADR-057 — Dowolny liniowy czujnik 4–20 mA: profile, filtr, alarmy i Home Assistant (2026-12-19)
- Kontekst: do modułu RS485 właściciel chce podłączać też sondy gleby i inne przetworniki, z własną skalą i bez
  kompilacji firmware. Obecny czujnik ciśnienia ma działać dalej bez ponownej konfiguracji. Pomiary nadal tylko informują.
- Decyzja:
  - **Jedno przeliczanie, profile jako dane.** `scale_current()` liczy na liczbach całkowitych i zaokrągla raz; profil
    (`sensor_profiles.cpp`) podaje jednostkę, precyzję i klasę Home Assistant. Ciśnienie zostaje w milibarach z dotychczasowym
    zaokrąglaniem i dolną granicą, reszta w milionowych częściach jednostki. Profile podaje `GET config` (`sensor_types`), więc
    panel i serwer nie mają własnych kopii tabeli.
  - **Jeden zapis skali na typ.** Ciśnienie: `min_mbar`, `max_mbar`, `offset_mbar`. Pozostałe: `value_4ma`, `value_20ma`,
    `offset`. Pola z drugiego zapisu są odrzucane, żeby dwie skale nie mogły sobie przeczyć. Ustawienia domyślne nie są
    zapisywane, dlatego konfiguracja ciśnienia z 0.6.0-rc.4 zostaje bajt w bajt taka sama.
  - **Stany.** Nowe typy przy 20 mA mają stan `saturated` z wartością graniczną („co najmniej tyle”), bo 100 % wilgotności
    powietrza to zwykły odczyt; ciśnienie zachowuje `over` bez wartości. W zakresie modułu 4–20 mA producent podaje wyjście
    4000–20000 µA, więc przerwa może wyglądać jak 4 mA: nowe typy mają wtedy stan `range_floor` bez wartości. Wartość 3600–3999 µA
    to nadal pomiar, liczony wprost poza początek skali. `quality` (`good`, `limit`, `none`) zwalnia klienta ze znajomości stanów.
  - **Pamięć w jednym miejscu.** `SensorMonitor` działa w zadaniu magistrali i rusza się raz na nową próbkę (numer próbki
    nadaje `Rs485Manager`), niezależnie od zapytań. Po przerwie oraz po zmianie skali lub wejścia filtr zaczyna od nowa.
  - **Alarmy** `sensor_low` i `sensor_high` to ostrzeżenia w istniejącej tabeli alarmów, po jednym na czujnik. Nie blokują
    uzbrojenia. Cisza na magistrali nie kończy alarmu, a nasycenie może go zgłosić, ale nie skasować. Histereza co najmniej
    0,1 % skali jest wymagana: bez niej szum zapisywałby zdarzenia do flash przy każdej próbce.
  - **MQTT.** `B/sensor/<id>/state` i encje z `unique_id` `<sterownik>_sensor<id>`. Encje są pod osobnym węzłem discovery
    `<sterownik>_sensor`, który sterownik sam subskrybuje. Dzięki temu po restarcie znajduje i kasuje encje czujników
    usuniętych bez połączenia, a nie odbiera przy tym pozostałych encji.
  - **Starszy klient.** `GET config` podaje `sensor_schema: 2`. Zapis bez tego pola zachowuje sekcje i pola, których klient
    nie zna, a zapis, który usunąłby czujnik nowego typu, jest odrzucany (`old_client`). Brak `sensors` w żądaniu znaczy „bez zmian”,
    usuwa dopiero `[]`.
  - **Serwer może zmieniać czujniki tokenem API.** Sekcja `sensors` przestaje być chroniona sesją hasła, bo żaden odczyt nie
    wpływa na podlewanie, a token i tak może zmieniać programy. Magistrala i lista modułów (`rs485`) zostają chronione.
    Potwierdzone przez właściciela 2026-12-19.
  - **Historia w serwerze (schemat 4)** dzieli się na serie: czujnik, typ i jednostka. Zmiana typu lub jednostki zaczyna nową
    serię, a starsza zostaje do obejrzenia osobno. Zapisane ciśnienie przechodzi bez przeliczania.
  - **Limit 16 czujników** zamiast 8. Pełna konfiguracja płytki z 16 czujnikami ma 20,7 KB przy limicie 24 KB. Konfiguracja,
    która po zapisaniu nie zmieściłaby się w pamięci, jest teraz odrzucana przed zastosowaniem (`too_large`), a nie po nim.
- Odrzucone: osobna lista dla nowych czujników (stary firmware wczytałby konfigurację, ale panel, serwer i walidacja musiałyby
  łączyć dwie listy); liczby zmiennoprzecinkowe w przeliczaniu (inne zaokrąglanie ciśnienia niż dotąd); alarm krytyczny
  (zatrzymałby podlewanie); lista usuniętych encji w NVS (zbędny zapis flash).
- Konsekwencje: zastępuje w ADR-054 brak stanu i uśredniania, a w ADR-052 ochronę sekcji `sensors`. **Po powrocie do firmware
  0.6.0-rc.4 lub starszego konfiguracja z nowym typem czujnika zostanie odrzucona i sterownik wystartuje z ustawieniami
  domyślnymi, bez sekcji i programów:** przed takim powrotem trzeba usunąć nowe czujniki. Baza serwera w schemacie 4 nie
  otworzy się w starszym serwerze. Nowy HIL-37, wymagany od 0.6.0.

## ADR-058 — Cofnięcie firmware z serwera wymaga osobnego potwierdzenia (2026-12-21)

- Kontekst: serwer domyślnie proponował najnowsze wydanie stabilne, nawet gdy w sterowniku działała nowsza wersja pre-release.
  Jedno kliknięcie mogło wgrać 0.5.0 na 0.6.0-rc.5, a starszy firmware odrzuca konfigurację z nowymi czujnikami i startuje bez
  sekcji i programów (ADR-057).
- Decyzja (właściciel, 2026-12-21): domyślnie wybrana wersja nigdy nie jest starsza od zainstalowanej. Starszą można wybrać
  ręcznie, a serwer przyjmuje ją tylko z `allow_downgrade: true`, o co interfejs pyta osobno. Serwer porównuje z wersją odczytaną
  ze sterownika tuż przed wysłaniem, nie z zapisaną w bazie.
- Odrzucone: blokada starszych wersji, bo powrót bywa potrzebny właśnie wtedy, gdy nowa wersja ma błąd.
- Konsekwencje: wersji spoza schematu wydań (własne buildy) nie da się porównać, więc nie wymagają drugiego potwierdzenia.

## ADR-059 — Jedna kontrola próbnego startu nowej wersji (2026-12-21)

- Kontekst: nowy obraz zatwierdzały dwa miejsca. Kontrola z ADR-032 sprawdza go po 60 s, ale starszy kod w `app_main` zatwierdzał go
  już po około 32 s, bez sprawdzenia serwera WWW, NVS i konfiguracji. Obraz bez działającego panelu zostawał więc na stałe, a powrót
  po zaniku zasilania działał tylko przez pierwsze pół minuty. Do tego kontrola z ADR-032 wymagała wyłączonych wyjść, więc podlewanie
  w czasie próby mogło po 180 s cofnąć sprawną wersję i zamknąć zawór w trakcie pracy.
- Decyzja: zatwierdza tylko `ota_trial_check()`. Ocenia `ota_health_input()` w `gc_core`, więc sprawdzają ją testy hosta. Wyjście
  włączone nie jest usterką, usterką jest stan nieznany.
- Tryb awarii sam nie cofa wersji, tak jak dotąd: przyczyną bywa sprzęt, a po awarii wyjścia i tak są wyłączone.
- Konsekwencje: powrót na płytce sprawdza nowy HIL-38, wymagany od 0.6.0 (decyzja właściciela 2026-12-21; HIL-26 zamknięto bez
  tej próby). Przez pierwszą minutę po aktualizacji zanik zasilania przywraca poprzednią wersję.

## ADR-060 — Projekt konfiguracji w serwerze: konflikt zamiast utraty zmian (2026-12-21)

- Kontekst: zmiana konfiguracji w sterowniku podczas edycji w serwerze kasowała edycję, zapis projektu w konflikcie zawsze się nie
  udawał, a projekt przeniesiony na nową wersję niósł stare sekcje lokalne i sterownik odrzucał go w kółko (`session_required`).
- Decyzja:
  - Klient wysyła z projektem konfigurację, od której zaczął (`base_config`). Gdy sterownik ma już nowszą, serwer zapisuje projekt
    w stanie `conflict`. Decyzja o przeniesieniu zawsze należy do użytkownika, który widzi wszystkie trzy wersje.
  - Przy przenoszeniu sekcje chronione sesją hasła (ADR-024) serwer bierze ze sterownika. Lista jest w `manager.py`, a test porównuje ją
    z firmware.
  - Projekt jest stosowany pojedynczo. W tym czasie zapis, przeniesienie i odrzucenie dostają `apply_in_progress`.
- Odrzucone: automatyczne łączenie zmian z obu stron, bo sekcje i programy odwołują się do siebie i wynik mógłby podlewać inaczej, niż
  chciała którakolwiek strona.
- Konsekwencje: klient bez `base_config` dostaje jak dotąd `stale_base`.

## ADR-061 — Wyświetlacz OLED przy sterowniku (2026-12-21)

- Stan: projekt przyjęty przez właściciela; zaimplementowany 2026-12-22 w `0.6.0-rc.9`, sprawdzony na hoście i w symulatorze.
  Na płytce od 2026-12-22 (`0.6.0-rc.11`); HIL-39 zamknięty decyzją właściciela 2026-12-23, bez próby zwarcia SDA/SCL.
- Kontekst: właściciel chce widzieć stan sterownika bez telefonu. Moduł 1,3″ 128×64 I2C, według opisu aukcji SH1106, w osobnej obudowie
  blisko sterownika.
- Decyzja, sprzęt:
  - Osobna magistrala I2C na drugim sprzętowym kontrolerze ESP32-S3: SDA GPIO1, SCL GPIO2 z listwy pinów (`HARDWARE.md`). Piny SCL/SDA
    listwy to magistrala przekaźników i RTC, więc zwarcie na kablu wyświetlacza zatrzymałoby podlewanie. Zasilanie 3,3 V, nie 5 V.
  - Układ do wyboru w ustawieniach, SH1106 albo SSD1306, bo opisy aukcji bywają błędne.
- Decyzja, zachowanie:
  - Wyświetlacz tylko czyta stan. Domyślnie wyłączony, osobne zadanie o niskim priorytecie; po kilku błędach przerywa próby i ponawia je
    co jakiś czas. Awaria nie wpływa na wyjścia, STOP ani harmonogram.
  - Ekrany przy zdarzeniach: podlewanie (duży czas, lista kolejki albo na zmianę), wsiąkanie, deszcz z odliczaniem, rozbrojony i alarm.
    Alarm ma pierwszeństwo i nie da się go wyłączyć.
  - Ekrany w spoczynku, każdy włączany osobno, z własną kolejnością. Domyślnie włączone: następny start, czujnik z wykresem, najbliższe
    starty, duży zegar, informacje. Domyślnie wyłączone: wszystkie czujniki, sekcje 1–8, ostatnie podlewanie, wejścia, korekta.
  - Panel, nowa podstrona Konfiguracja → Wyświetlacz: układ i adres, jasność dzienna i nocna (cisza nocna z sygnalizacji), obrót o 180°,
    czas zmiany ekranu i wygaszania, wybór ekranów, podgląd na żywo.
  - Wygaszanie po czasie, bo OLED się wypala. Budzi alarm, start podlewania i krótkie wciśnięcie przycisku uzbrojenia.
- Odrzucone: wspólna magistrala z przekaźnikami (błąd I2C oznacza stan nieznany i zatrzymanie), programowe I2C (drugi kontroler jest wolny).
- Konsekwencje: nowy HIL-39 z odłączaniem kabla i zwarciem SDA/SCL w trakcie podlewania, wymagany przed stabilną 0.6.0. Zostaje wspólne
  zasilanie 3,3 V: zwarcie w kablu może zresetować sterownik, stąd zalecany bezpiecznik polimerowy na VCC. Litrów nie ma, bo sterownik
  nie zna przepływu. Wykres czujnika zbiera dane w RAM i po restarcie zaczyna się od zera.
- Uszczegółowienie przy implementacji (2026-12-22):
  - Alarm krytyczny zajmuje ekran na stałe, ostrzeżenie co drugą zmianę, żeby nie zasłaniało podlewania. Stary alarm nie trzyma
    ekranu włączonego; budzi go tylko nowy.
  - Podczas podlewania i wsiąkania ekran nie gaśnie. Wykres ma punkt co 2 min (ok. 4 h), „ostatnie podlewanie” pamięta tylko
    program od startu sterownika.
  - Trzy nieudane obrazy z rzędu albo brak odpowiedzi przy starcie dają 30 s przerwy. Zadanie nie jest pilnowane przez watchdog.
  - Czcionka DejaVu Sans Mono zamiast Unifont z makiet, bo Unifont jest na GPL, a projekt na Apache-2.0. Wygląd liter lekko się różni.
  - Sekcja `display` nie jest chroniona sesją hasła, bo wyświetlacz tylko pokazuje stan.

## ADR-062 — HIL-34 i HIL-37 zamknięte bez prób z przewodami (2026-12-26)
- Kontekst: stabilna 0.6.0 wymaga HIL-34…39. W HIL-34 i HIL-37 zostały próby, które wymagają odłączania przewodów i zasilania modułu,
  odkładane od 2026-12-19 do docelowego okablowania, oraz STOP w trakcie wyszukiwania modułów.
- Decyzja właściciela: oba testy dostają `PASS` w wykonanym zakresie, wydanie 0.6.0 wychodzi 2026-12-27.
- **Niewykonane na płytce:** przerwa w przewodzie A magistrali, przerwany przewód czujnika, zanik zasilania modułu (także przy aktywnym alarmie
  i po zmianie adresu), STOP w trakcie wyszukiwania, drugi moduł, przetwornik innej wielkości niż ciśnienie.
- Dlaczego ryzyko jest ograniczone: czujniki i RS485 tylko informują, nie uruchamiają ani nie zatrzymują podlewania (ADR-052, ADR-057), są domyślnie
  wyłączone i działają w osobnym zadaniu. Utratę łączności z modułem sprawdzono na płytce zmianą prędkości magistrali, a przerwany przewód,
  utratę modułu i STOP w tych stanach na hoście i w symulatorze.
- Możliwe skutki: błędny albo spóźniony opis stanu czujnika, moduł pod starym adresem po zaniku zasilania.
- Konsekwencje: raport HIL i noty wydania 0.6.0 wymieniają niewykonane punkty. Przy docelowej instalacji próby trzeba wykonać, a wynik
  dopisać w `HARDWARE_VALIDATION.md`.

## ADR-063 — Przepływomierz impulsowy na wejściu cyfrowym (2026-12-31)
- Stan: etap 1 zaimplementowany w `0.7.0-rc.1`, sprawdzony na hoście i w symulatorze. Na płytce próba z dmuchaniem 2026-12-31, HIL-40 w toku.
- Kontekst: właściciel ma czujnik turbinowy YF-B10 (2–50 l/min, F = 8·Q − 4). Nie jest jeszcze w rurze, ale turbinka obraca się od dmuchania,
  więc obsługę można uruchomić wcześniej.
- Decyzja:
  - Impulsy liczy sprzęt (PCNT). Wejścia są próbkowane co 50 ms, a przy 50 l/min impuls przychodzi co 2,5 ms. Licznik dzieli pin ze zwykłym
    odczytem wejścia i jest sprawdzany co 500 ms w zadaniu serwisowym; osobne zadanie kosztowałoby kilka KB wewnętrznej pamięci.
  - Osobna sekcja `config.flow`, a nie nowa funkcja wejścia ani typ czujnika. Firmware 0.6.0 pomija nieznaną sekcję, ale nieznaną wartość
    odrzuca z całą konfiguracją: po powrocie do 0.6.0 (ADR-059) sterownik ruszyłby bez sekcji i programów.
  - Kalibracja to impulsy na litr i przesunięcie w Hz, bo wzór producenta nie przechodzi przez zero. Przesunięcie liczy się tylko w czasie,
    gdy są impulsy; inaczej stojąca woda dodawałaby 0,5 l/min.
  - Wejście z przepływomierzem jest dla silnika wyłączone. Wolne impulsy przechodziłyby przez filtr i zapełniały historię w pamięci flash.
    Nie może mieć innej funkcji.
  - Sekcja jest chroniona sesją hasła, jak `inputs`. Suma litrów zapisuje się najwyżej raz na minutę, jak liczniki (ADR-043).
  - Stan bez impulsów nazywa się `no_pulses`, nie „brak przepływu”, bo odłączony czujnik wygląda tak samo.
- Odrzucone: przerwanie GPIO na każdy impuls (zakłócenia na przewodzie obciążałyby procesor), liczenie w pętli silnika.
- **Etap 2, nie zaimplementowany:** alarm braku lub nadmiaru wody i przepływu przy zamkniętych zaworach, litry na sekcję i program, historia
  i wykresy w serwerze, ekran OLED. Progi mają sens dopiero po pomiarach w prawdziwej instalacji.
- Zasilanie czujnika (właściciel, 2026-12-31): 5 V z osobnego, izolowanego źródła, minus tylko do DGND. 24 V przez COM odrzucone: producent nie
  podaje, jak COM jest zasilany. Instrukcja: [FLOW_METER.md](FLOW_METER.md).
- Konsekwencje: nowy HIL-40, wymagany od 0.7.0, wykonywany na sucho. Dokładność i kalibracja z wodą zostają do montażu w rurze, więc do tego
  czasu noty wydania muszą podawać, że dokładność jest niesprawdzona.
