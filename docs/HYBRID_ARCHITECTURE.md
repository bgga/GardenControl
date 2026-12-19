# Architektura hybrydowa: sterownik ESP32 + GardenControl Server

Status dokumentu: obowiązujący kierunek architektury od 2026-12-11 (ADR-024). Stan implementacji każdego elementu: `docs/STATUS.md`.

## 1. Zasada nadrzędna

GardenControl składa się z dwóch niezależnych warstw:

1. **Sterownik ESP32** (firmware) — autonomiczny wykonawca. Steruje przekaźnikami, czyta wejścia, wykonuje harmonogramy i egzekwuje wszystkie reguły z `docs/SAFETY.md`. Działa w pełni bez serwera, bez brokera MQTT i bez Internetu.
2. **GardenControl Server** (opcjonalny) — centralna aplikacja w Dockerze. Zarządza wieloma sterownikami, przechowuje historię i statystyki, daje wygodny interfejs. Każda jego akcja jest **prośbą** do sterownika, którą sterownik może odrzucić.

Konsekwencje:
- Sterownik jest źródłem prawdy o stanie fizycznych wyjść i o obowiązującej konfiguracji wykonawczej (sekcje, programy, limity). Serwer przechowuje jedynie projekt zmian (desired) i kopię stanu zgłoszonego (reported).
- Serwer nie ma żadnej ścieżki do przekaźników poza poleceniami, które firmware przepuszcza przez tę samą kolejkę `CommandBus`, walidację i `SafeOutputs` co polecenia z lokalnego WWW. Nie istnieje polecenie „przekaźnik ON”.
- Utrata serwera, brokera lub LAN nie przerywa zdrowego cyklu i nie zmienia deadline (już wymagane przez SAFETY.md). Serwer nie przechowuje poleceń „na później” (brak store-and-forward dla startów).
- Lokalny panel WWW sterownika pozostaje jako interfejs awaryjny, diagnostyczny i serwisowy — bez zmian funkcjonalnych.

## 2. Analiza istniejących komponentów

Stan z 2026-12-11, sprzed rozpoczęcia prac nad serwerem; późniejsze zmiany opisują [DECISIONS.md](DECISIONS.md) i [CHANGELOG.md](../CHANGELOG.md).

| Komponent | Plik(i) | Decyzja |
|---|---|---|
| Rdzeń `gc_core`: silnik, `CommandBus`, `SafeOutputs`, scheduler, TZ, walidacja konfiguracji, alarmy | `components/gc_core/src/{controller,commands,safe_outputs,scheduler,tz,config}.cpp` | **bez zmian** — to fundament bezpieczeństwa; serwer korzysta wyłącznie z istniejących poleceń |
| Historia (`EventLog`, `HistoryStore`, `seq` monotoniczne między restartami) | `events.cpp`, `history_store.cpp` | **bez zmian** — `GET history?since=` wystarcza do synchronizacji |
| Konfiguracja z `revision` i `expected_revision` (409 `revision_conflict`) | `config.cpp`, `api.cpp` | **bez zmian** — gotowy mechanizm optymistycznej kontroli wersji |
| REST API v1 | `api.cpp` | **rozszerzenie addytywne**: `info.proto`/`caps`, tokeny API dla serwera (`auth/tokens`) |
| Uwierzytelnianie (hasło + sesje) | `auth.cpp` | **rozszerzenie addytywne**: do 4 tokenów API (hash SHA-256 w NVS), bez prawa zarządzania hasłem i tokenami; unieważniane przy zmianie hasła |
| Most MQTT (`MqttBridge`): `state`, `availability` + LWT, `cmd/#`, `cmd_result`, deduplikacja `request_id`, okno po połączeniu, odrzucanie retained/DUP/stale, rate limit | `mqtt_bridge.cpp` | **rozszerzenie addytywne**: temat `meta` (wersja protokołu, `boot_id`, revision, ostatni `seq`), strumień `event`, pola `proto`/`ts`/`boot_id` w `cmd_result`, `request_id` także dla STOP, `revision` w `state` |
| Lokalny panel WWW | `web/` | **bez zmian** (interfejs awaryjny/serwisowy) |
| Symulator | `simulator/main.cpp` | **rozszerzenie**: opcja `--device-id` (wiele instancji dla testów serwera) |
| Platforma ESP32 (`gc_platform`) | `net.cpp`, `controller_app.cpp` | **minimalne zmiany**: `boot_id` z generatora losowego, przekazanie `EventLog` do mostu MQTT |
| Testy hosta, symulacje awarii, E2E MQTT | `tests/` | **bez zmian** + nowe przypadki dla rozszerzeń |
| Build, `dist/`, commissioning | `scripts/` | **bez zmian** |

Wszystkie rozszerzenia firmware są addytywne: urządzenie z nowym firmware działa z dotychczasowym Home Assistant i lokalnym WWW identycznie jak 0.2.0.

## 3. Podział odpowiedzialności

| Funkcja | Sterownik ESP32 | Serwer |
|---|---|---|
| Przekaźniki, wejścia, Modbus RTU, watchdog, RTC, SNTP | wykonuje | — |
| Bezpieczeństwo (limity, STOP, FAULT, UNKNOWN, break-before-make) | egzekwuje, niezależnie od serwera | wyświetla; nie może obejść |
| Harmonogramy | wykonuje lokalnie (konfiguracja w NVS) | edytuje projekt, wysyła jako nową wersję konfiguracji |
| Ręczne sterowanie | wykonuje albo odrzuca | wysyła polecenie z `request_id` i czeka na potwierdzenie |
| Historia | trwały ring 1 MB (~7 600 zdarzeń) | archiwum długoterminowe w SQLite, synchronizacja przyrostowa |
| Statystyki, koszty i zużycie wody, kalendarz, mapa ogrodu | — | oblicza i przechowuje (dane pomocnicze serwera, np. wydatek sekcji l/min, cena za m³) |
| Pogoda | — | opcjonalny dostawca; tylko propozycja korekty `adjust_pct` do zatwierdzenia przez użytkownika |
| Alarmy | wykrywa, zatrzaskuje, blokuje uzbrojenie | agreguje z wielu sterowników + alarmy serwera (np. sterownik offline), powiadomienia |
| Użytkownicy | jedno hasło administratora + tokeny API | konta z rolami `admin` / `operator` / `viewer` |
| Kopie zapasowe | eksport konfiguracji (bez sekretów) | kopia bazy SQLite i konfiguracji wszystkich sterowników |
| Firmware | aktualizacja z panelu lub z serwera, kontrola obrazu, rollback z kontrolą zdrowia (od 0.4.0, ADR-032) | lista wydań GitHub, rejestr obrazów zgodnych z SHA256SUMS, wysyłka tokenem z uprawnieniem `firmware` (ADR-034, ADR-039) |
| OTA | tylko rozbrojony, zawory zamknięte | nie może wymusić |

## 4. Topologia wdrożenia

```mermaid
flowchart LR
  subgraph LAN_IoT[VLAN / LAN urządzeń]
    D1[ESP32 #1<br/>firmware + lokalne WWW]
    D2[ESP32 #2]
  end
  subgraph Docker[Host Docker]
    T[Traefik<br/>TLS, opcjonalny]
    S[GardenControl Server<br/>FastAPI + React PWA<br/>SQLite]
    M[(Broker MQTT<br/>istniejący lub z compose)]
  end
  B[Przeglądarka / PWA] -->|HTTPS| T --> S
  S <-->|MQTT: meta, state, event, cmd, cmd_result| M
  D1 <-->|MQTT| M
  D2 <-->|MQTT| M
  S -->|REST v1: config, history, diagnostics| D1
  S -->|REST v1| D2
  HA[Home Assistant<br/>opcjonalnie] <-->|MQTT Discovery| M
  U[Użytkownik w ogrodzie] -->|HTTP LAN, awaryjnie| D1
```

- Kanał zdarzeń i poleceń: MQTT (QoS1, polecenia nigdy retained). Kanał danych masowych i kontroli wersji: REST v1 (konfiguracja, historia, diagnostyka). Szczegóły: `docs/PROTOCOL.md`.
- Gdy broker jest niedostępny, serwer przełącza się na odpytywanie REST (`GET status` co 5 s) i wysyła polecenia przez REST.
- Sterownik z czujnikami jest odpytywany przez REST co 5 s także przy działającym MQTT, bo odczyty są tylko w `GET status` (ADR-055).
- Serwer może korzystać z istniejącego brokera (zmienne środowiskowe) albo z brokera z profilu `compose` (`mqtt`). Broker produkcyjny i jego ACL konfiguruje właściciel; serwer niczego nie zmienia w brokerze.

## 5. Zachowanie przy awariach

| Awaria | Sterownik | Serwer |
|---|---|---|
| Serwer wyłączony / restart | pracuje dalej; harmonogramy, deadline i STOP bez zmian | po starcie: odczyt `meta` (retained), dociągnięcie historii od ostatniego `seq`, odświeżenie konfiguracji |
| Broker MQTT niedostępny | pracuje dalej; esp-mqtt łączy się ponownie z backoffem; polecenia startu w ciągu 3 s po połączeniu odrzucane | stan „MQTT niedostępny”, odpytywanie REST, polecenia przez REST |
| LAN niedostępny | pracuje dalej (SAFETY.md); STOP lokalny: przycisk DI, panel na miejscu, odcięcie zasilania zaworów | sterownik „offline” po LWT lub przeterminowaniu stanu; polecenia odrzucane od razu (`device_offline`), nie kolejkowane |
| Restart sterownika | wyjścia OFF, rozbrojony (ADR-013); po zaniku zasilania może sam wrócić do pracy, jeśli włączono tę opcję (ADR-040); nowy `boot_id` | wykrywa nowy `boot_id`, oznacza oczekiwane stany jako nieaktualne, dociąga historię (luka numeracji po restarcie jest normalna) |
| Konflikt edycji konfiguracji (lokalne WWW i serwer) | przyjmuje tylko zapis z aktualnym `expected_revision` | `409 revision_conflict` → projekt oznaczony jako konflikt; użytkownik wybiera wersję sterownika albo przenosi zmiany na nową wersję |
| Zegar sterownika nieważny | brak startów z harmonogramu; polecenia MQTT z `ts` odrzucane jako `stale` | pokazuje `time_valid=false`; polecenia przez REST nadal możliwe (silnik i tak wymaga uzbrojenia) |
| Przepełnienie historii w sterowniku przy długim braku serwera | ring nadpisuje najstarsze zdarzenia | wykrywa lukę (`oldest_seq` > ostatni zsynchronizowany `seq` + 1) i oznacza ją w archiwum |
| Uszkodzona baza serwera | bez wpływu | odtworzenie z kopii; konfiguracja wykonawcza i tak jest w sterownikach |

## 6. Bezpieczeństwo komunikacji

- Sterowniki i broker w zaufanym LAN/VLAN. HTTP i MQTT na sterowniku bez TLS (P1) — serwer nie może tego zmienić; TLS dla przeglądarki zapewnia Traefik przed serwerem.
- Serwer uwierzytelnia się w sterowniku tokenem API (`Authorization: Bearer gct_…`) wygenerowanym przez administratora w lokalnym panelu/API sterownika. Token nie pozwala zmienić hasła ani tworzyć tokenów. Zmiana hasła sterownika unieważnia wszystkie tokeny. Dla firmware 0.2.0 (bez tokenów) serwer może zalogować się hasłem — tryb zgodności, hasło przechowywane w bazie serwera (patrz ryzyka w `docs/PROTOCOL.md`).
- Broker: osobne konta dla każdego sterownika i dla serwera, ACL ograniczony do `<base_topic>/<device_id>/#` (sterownik) i `<base_topic>/+/#` (serwer). Brak anonimowego dostępu w produkcji.
- Serwer: konta użytkowników (scrypt), sesje w ciasteczku `HttpOnly; SameSite=Strict` + nagłówek CSRF dla mutacji, role, limity prób logowania, brak sekretów w logach i kopiach eksportowanych.
- Serwer nigdy nie publikuje retained na tematach `cmd/…`, a firmware i tak takie odrzuca.

## 7. GardenControl Server — budowa

```
server/
  backend/            # Python 3.13, FastAPI, SQLite (stdlib sqlite3), aiomqtt, httpx
    gcserver/
      app.py          # FastAPI, cykl życia
      api.py          # endpointy REST serwera, role, CSRF, WebSocket
      db.py           # schemat, migracje (PRAGMA user_version)
      security.py     # hasła, tokeny, kod konfiguracyjny, limit prób logowania
      manager.py      # sterowniki: dostępność, polecenia, synchronizacja konfiguracji i historii
      mqtt_link.py    # subskrypcja meta/state/event/cmd_result, publikacja cmd
      rest_client.py  # klient REST v1 sterownika
      protocol.py     # wiadomości protokołu proto 1
      hub.py          # rozsyłanie zmian stanu do przeglądarek (WebSocket)
      settings.py, stats.py, weather.py, notify.py, backup.py, firmware.py
    tests/            # pytest
  frontend/           # React + TypeScript + Vite + Tailwind CSS + komponenty w stylu shadcn/ui + ECharts
  Dockerfile          # wieloetapowy: build frontendu → obraz Pythona
compose.yaml          # server (+ profile: mqtt, sim)
compose.traefik.yaml  # etykiety Traefik (nakładka)
shared/protocol/      # schematy JSON protokołu (wspólne dla testów firmware i serwera)
```

- Baza: SQLite w trybie WAL w wolumenie `/data`. Tabele: `users`, `sessions`, `devices`, `zone_meta` (dane serwera: wydatek, powierzchnia, kolor, obszar na mapie), `garden_map`, `config_drafts`, `commands` (audyt i potwierdzenia), `events` (archiwum, klucz `(device_id, seq)`), `history_gaps`, `runs` (zrekonstruowane cykle podlewania), `alarms`, `notifications`, `audit`, `settings`, `firmware_images`.
- Aktualizacje na żywo: WebSocket `/api/ws` wysyła zmiany stanu urządzeń, wyniki poleceń i nowe alarmy; frontend przy braku WebSocket odpytuje REST.
- Interfejs: PL/EN, jasny/ciemny, responsywny, PWA (manifest + service worker cache'ujący wyłącznie zasoby aplikacji, nigdy odpowiedzi API).
- Funkcje bez pokrycia w firmware (czujniki przepływu, ciśnienia i wilgotności) są w UI jawnie oznaczone jako niedostępne — nie udajemy działania.

## 8. Monorepo

Analiza układu docelowego `firmware/`, `server/`, `simulator/`, `installer/`, `shared/`, `docs/`:

| Element | Wpływ przeniesienia | Decyzja |
|---|---|---|
| Firmware (`CMakeLists.txt`, `main/`, `components/`, `sdkconfig.defaults*`, `partitions.csv`) | ESP-IDF zakłada projekt w katalogu głównym `idf.py`; zmiana ścieżek w `scripts/build.sh`, `package_dist.py`, `host/CMakeLists.txt`, testach, dokumentacji HIL i instrukcjach flash; ryzyko utraty bajtowej powtarzalności obrazu względem `dist/0.2.0` tuż przed testami sprzętowymi | **bez przenoszenia teraz**; migracja do `firmware/` po zaliczeniu HIL jako osobny krok z porównaniem obrazów |
| `simulator/`, `host/`, `tests/`, `web/` | zależne od ścieżek CMake rdzenia | bez zmian |
| `server/` | nowy katalog | **utworzony** |
| `shared/protocol/` | nowy katalog, schematy JSON | **utworzony** |
| `installer/` | strona instalatora firmware (ESP Web Tools, GitHub Pages) | **utworzony** w sesji 4 (ADR-028) |

Repozytorium jest więc już monorepo w sensie logicznym (firmware w katalogu głównym + `server/` + `shared/`); fizyczna reorganizacja firmware nastąpi dopiero, gdy nie będzie zagrażać wydaniu przeznaczonemu do testów sprzętowych.

## 9. Kolejność i bramki

1. Wydanie 0.2.0 (tag `v0.2.0`) było wersją pierwszych testów HIL; bramkę HIL zamknięto na 0.4.0 (pierwsze wydanie stabilne, 2026-12-13).
2. Prace hybrydowe na `master` (od scalenia 2026-12-11, wcześniej gałąź `feature/hybrid-server`); rozszerzenia firmware wchodzą tylko z pełną regresją (`scripts/test.sh`) i buildem ESP32-S3 bez ostrzeżeń.
3. Serwer nie zmienia statusu bezpieczeństwa: każde wydanie firmware jest UNVERIFIED_HARDWARE do przejścia własnego raportu HIL. Serwer ma osobne wydania bez bramki HIL (ADR-038).
