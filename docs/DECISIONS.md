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
- Decyzja: `POST /api/v1/auth/login` zwraca losowy token (128 bit), przesyłany w `Authorization: Bearer`. Brak ciasteczek → brak wektora CSRF. Hasło: PBKDF2-HMAC-SHA256, sól 16 B, iteracje zapisane z hashem. Pierwsze uruchomienie: brak hasła → losowy 8-cyfrowy kod setup wypisany wyłącznie na konsoli szeregowej USB (w symulatorze na stdout), ważny 30 min od startu; ustawienie hasła wymaga kodu. Ograniczenie prób logowania (wykładnicze opóźnienie). Restrykcyjne CSP, brak inline JS, brak `innerHTML` dla danych.
- Konsekwencje: HTTP w LAN bez TLS — token może zostać podsłuchany w niezaufanej sieci; dokumentacja zaleca izolowany VLAN lub reverse proxy z TLS. Role read-only = P1.

## ADR-008 — Konfiguracja JSON, dwie kopie z CRC, sekrety osobno
- Decyzja: konfiguracja (bez sekretów) jako JSON z `schema_version` i `revision`. Zapis naprzemiennie do slotów A/B (NVS blob na urządzeniu, pliki z `fsync`+`rename` na hoście) z nagłówkiem: magic, wersja, revision, długość, CRC32. Odczyt wybiera najnowszy poprawny slot. Sekrety (hash hasła, hasło MQTT) w osobnej przestrzeni, nigdy w eksporcie.
- Konsekwencje: przerwany zapis nie niszczy poprzedniej poprawnej konfiguracji.

## ADR-009 — Czas: monotoniczny dla deadline, UTC dla harmonogramu, reguły POSIX TZ w rdzeniu
- Decyzja: deadline i limity wyłącznie z zegara monotonicznego. Harmonogram: każde wystąpienie (program, data lokalna, slot) przeliczane na chwilę UTC; okno oceny (ostatni_UTC, teraz_UTC]. Nieistniejąca godzina lokalna (wiosna) → pominięta z logiem; niejednoznaczna (jesień) → pierwsze wystąpienie, deduplikacja. Skok czasu > 120 s lub wstecz → brak catch-up, log. Czas nieważny → brak startów automatycznych + alarm ostrzegawczy. Strefa: reguła POSIX `CET-1CEST,M3.5.0,M10.5.0/3` (Europe/Warsaw) parsowana w rdzeniu.

## ADR-010 — MQTT/HA: przyciski + liczba zamiast przełącznika, odrzucanie retained
- Decyzja: encje HA: `button` start/stop, `number` czasu ręcznego (ograniczony do max sekcji), `binary_sensor`/`sensor` stanu. Brak encji `switch` dla przekaźników. Komendy z flagą retain odrzucane; clean session; komendy w ciągu 3 s po (re)subskrypcji odrzucane; duplikaty nie przedłużają podlewania (start działającej/zakolejkowanej sekcji odrzucany). Uzbrajanie przez MQTT domyślnie wyłączone (`mqtt.allow_arm=false`); rozbrajanie i STOP dozwolone.

## ADR-011 — Narzędzia hosta bez dodatkowych zależności
- Decyzja: własny minimalny framework testów, własny minimalny serwer HTTP/1.1 (poll, jeden wątek) i klient MQTT 3.1.1 (QoS0/1, LWT) dla symulatora. Pinned `cmake==3.31.6`, `ninja==1.11.1.4` w `.venv`.
- Konsekwencje: brak bibliotek systemowych do instalacji (brak sudo). Klient MQTT symulatora nie trafia do firmware (tam esp-mqtt).

## ADR-012 — Commissioning jako osobna konfiguracja tego samego projektu
- Decyzja: `CONFIG_GC_COMMISSIONING=y` (plik `sdkconfig.defaults.commissioning`, katalog `build-commissioning`) kompiluje `commissioning_main` zamiast normalnej aplikacji: konsola USB, odczyty I2C/RTC/DI/ETH, test pojedynczego przekaźnika tylko lokalnie z konsoli, z potwierdzeniem i limitem 5 s. Brak WWW-sterowania, brak MQTT, brak harmonogramów.

## ADR-013 — Polityka po restarcie: zawsze rozbrojony
- Decyzja: po każdym starcie tryb `disarmed`, brak wznowienia przerwanego cyklu. Opcja automatycznego uzbrojenia nie jest zaimplementowana (wymaga osobnej walidacji — SAFETY.md).

## ADR-014 — Partycje 16 MB z dwiema partycjami OTA
- Decyzja: `nvs` 64 KB, `otadata`, `phy_init`, `ota_0`/`ota_1` po 3 MB, `storage` 1 MB (rezerwa P1), `coredump` 64 KB; reszta flash niewykorzystana (rezerwa). Rozmiary zweryfikowane narzędziem IDF przy buildzie (patrz STATUS). OTA = P1, ale układ gotowy.
