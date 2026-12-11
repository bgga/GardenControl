# Audyt GardenControl 0.3.0-dev (architektura hybrydowa)

Data: 2026-12-11. Audytowany kod: `master` @ `0b22cc2` (firmware 0.3.0-dev z protokołem `proto` 1, GardenControl
Server, CI/CD). Wcześniejszy audyt wersji 0.1.0 → 0.2.0: [AUDIT_REPORT.md](AUDIT_REPORT.md).

> **Status: UNVERIFIED_HARDWARE.** Wyniki pochodzą z testów hosta, sanitizerów, symulatora i kompilacji. Nic nie było
> uruchomione na płytce. Wydanie do testów sprzętowych pozostaje `v0.2.0`, którego ten audyt nie zmienia: tokeny API
> i `proto` 1 pojawiły się dopiero w 0.3.0-dev.

## 1. Zakres i metoda

| Wykonawca | Zakres |
|---|---|
| Audytor A (subagent) | zmiany w firmware od `v0.2.0` (`proto` 1, tokeny API, MQTT `meta`/`event`/`cmd_result`), reguły SAFETY.md, kontrakt sterownik↔serwer, symulator, CI/CD i integralność wydań |
| Audytor B (subagent) | backend serwera (uwierzytelnianie, CSRF, role, WebSocket, SQL, pliki, SSRF, sekrety, polecenia), UI, Docker/Compose/Mosquitto |
| Główny wątek | alerty GitHub code scanning (CodeQL), weryfikacja ustaleń, poprawki, testy regresji |

Audytorzy pracowali na kopii repozytorium (`git archive`), bez zmian w głównym repozytorium, bez Dockera i sprzętu,
wyłącznie na 127.0.0.1. Każde ustalenie było odtworzone sondą (test, skrypt) albo wskazane w kodzie. Każda poprawka
ma test regresji. Testy firmware uruchomiono także na kodzie sprzed poprawki: tam nie przechodzą. Ustalenia serwera
odtworzyły sondy audytora B na kodzie sprzed poprawki; nowe testy sprawdzają zachowanie po poprawce.

## 2. Podsumowanie

| Priorytet | Ustaleń | Naprawione | Częściowo | Backlog / bez zmian |
|---|---|---|---|---|
| Wysoki | 1 | 1 | 0 | 0 |
| Średni | 5 | 5 | 0 | 0 |
| Niski | 14 | 12 | 1 | 1 |
| Info | 7 | 4 | 1 | 2 |

Najpoważniejsze (A-1): **token API, czyli uprawnienie serwera, mógł obejść fizyczny przycisk STOP.** Przy wciśniętym
STOP `PUT config` z tokenem zmieniał funkcję wejścia na `none`, po czym token uzbrajał sterownik i włączał sekcję.
Tym samym sposobem token mógł przekierować MQTT na własny serwer i odebrać zapisane hasło brokera (A-2). Teraz
sekcje `inputs`, `master`, `limits`, `network` i `mqtt` oraz `config/reset` wymagają lokalnej sesji z hasłem.

## 3. Ustalenia i poprawki

### Firmware, kontrakt, CI/CD (audytor A)

| ID | Priorytet | Ustalenie | Status | Poprawka / test |
|---|---|---|---|---|
| A-1 | Wysoki | Token API zmienia konfigurację wejścia STOP przy wciśniętym przycisku, potem uzbraja i włącza sekcję — serwer omija STOP (SAFETY.md, ADR-024) | naprawione | `api.cpp`: token musi przesłać `inputs`, `master`, `limits`, `network`, `mqtt` bez zmian (`403 session_required`), `config/reset` tylko z sesją; test `audit A-1/A-2` (bez poprawki: 200 i uzbrojenie) |
| A-2 | Średni | Token zmienia `mqtt.host`/`port` → sterownik wysyła zapisane hasło brokera do wskazanego hosta | naprawione | jak A-1 (sekcja `mqtt` tylko z sesją) |
| A-3 | Średni | Bramka HIL wymaga tylko HIL-01…20 — wydanie 0.3.x mogłoby stać się stabilne bez HIL-21…23 | naprawione | `check_hil_report.py`: wymagane testy zależne od wersji (od 0.3.0 także HIL-21…23) + odmowa, gdy wiersz checklisty nie jest wymagany przez bramkę; sprawdzone na paczce z `dist/0.3.0-dev` |
| A-4 | Niski | Bramka porównuje raport tylko z `SHA256SUMS`, nie z plikami wydania ani zawartością zip; atestacja sprawdzana tylko `--repo` | naprawione | `--assets`: hash każdego pobranego pliku i obrazów w zip; `--signer-workflow …/release.yml` w *Promote* i instalatorze; sprawdzone: zmieniony plik → odmowa |
| A-5 | Niski | Po utracie zapisu hasła stare tokeny działają, także po ponownym `auth/setup` | naprawione | `auth.cpp`: bez hasła tokeny nie są ładowane, `setup()` je usuwa; test `audit A-5` |
| A-6 | Niski | Po powrocie do 0.2.0 retained `meta` (`proto` 1) zostaje: JSON disarm odrzucany, STOP bez `request_id` niepotwierdzony | częściowo | STOP zawsze także w kolejce bez `request_id` (`manager.py`); wykrywanie protokołu ze świeżych danych — backlog |
| A-7 | Niski | Dziury w numeracji historii wewnątrz strony nie są zapisywane jako `history_gaps` | naprawione | `sync_history` sprawdza każdą parę; test `test_history_gap_inside_page` |
| A-8 | Niski | `.venv-mqtt` i `.venv-server` instalowane z blokad bez hashy | backlog | `pip-compile --generate-hashes` + `--require-hashes` |
| A-9 | Info | Polecenia i zmiany z tokenem logowane jako `web` | backlog | `Origin::Api` (rozszerzenie schematu zdarzeń) |
| A-10 | Info | `request_id` w MQTT nie sprawdzany wzorcem REST (np. `"a b/x"`) | naprawione | `valid_request_id` w obu ścieżkach; nieprawidłowy id przy STOP nie jest odsyłany, STOP działa; test `audit A-10` |
| A-11 | Info | Odwołanie tokenu akceptuje tylko id ≤ 0xFFFF | naprawione | pełny zakres uint32 |

### Serwer, UI, Docker (audytor B)

| ID | Priorytet | Ustalenie | Status | Poprawka / test |
|---|---|---|---|---|
| B-1 | Średni | Limit 1 MiB sprawdzał tylko `Content-Length`: żądanie `chunked` bez logowania wczytywane w całości (sonda: RSS 57 → 882 MB) | naprawione | middleware ASGI `BodyLimit` liczy odebrane bajty; `mem_limit 512m`, `pids_limit 256` w Compose; test `test_chunked_body_is_bounded` |
| B-2 | Średni | Otwarty WebSocket działa po wylogowaniu, wyłączeniu/usunięciu użytkownika, zmianie hasła | naprawione | sesja sprawdzana co 5 s (bez przedłużania), zamknięcie 1008; testy dla 4 sposobów odebrania dostępu |
| B-3 | Średni | Viewer czyta adres webhooka (zwykle z sekretem); kopia „bez sekretów” go zawiera | naprawione | dla ról innych niż admin adres zamaskowany; kopia bez sekretów czyści `webhook_url`; test |
| B-4 | Niski | Zalew fałszywych nazw z rotowanych adresów czyścił całą tabelę blokad logowania | naprawione | wpisy `user:` tylko dla istniejących kont, usuwane tylko nieblokujące wpisy adresów; `GC_TRAEFIK_PROXY_IPS` (podsieć zamiast `*`); testy |
| B-5 | Niski | Czas logowania zdradza istniejące nazwy użytkowników | naprawione | atrapa scrypt dla nieznanych nazw |
| B-6 | Niski | Wiadomość z drugiego tematu bazowego przejmowała przyjęty sterownik (STOP do innej przestrzeni); `cmd_result` dopasowany tylko po `request_id` | naprawione | temat bazowy przypięty po przyjęciu; wynik akceptowany tylko od adresata; testy |
| B-7 | Niski | Dokumentacja: plik hasła MQTT 600 → nieczytelny dla uid 10001, serwer kończył się tracebackiem | naprawione | dokumentacja (katalog `secrets/` 700, plik 644), czytelny komunikat, `secrets/` w `.gitignore` |
| B-8 | Niski | Viewer oznaczał wszystkie powiadomienia (także krytyczne) jako przeczytane dla wszystkich | naprawione | wymagany operator; przycisk ukryty dla viewera; test |
| B-9 | Niski | Znacznik czasu `1e12` od sterownika → `/api/stats` 500 dla wszystkich; lista alarmów bez limitu | naprawione | znaczniki poza 2020–2100 zapisywane jako nieznane, statystyki odporne, maks. 64 alarmy na dokument; test |
| B-10 | Info | `GC_ALLOWED_HOSTS` nie obejmował `/api/ws` | naprawione | wspólne `Settings.host_allowed`; test |
| B-11 | Info | Mosquitto bez `max_packet_size`; brak konta HA w ACL; konfiguracje discovery mogą wskazać temat innego sterownika | częściowo | `max_packet_size 262144`; ACL dla HA — backlog |
| B-12 | Info | Automatyczna kopia i przywracanie na pętli zdarzeń (do 256 MiB w pamięci); `user_patch` zapisywał przed walidacją | naprawione | kopia w wątku przez osobne połączenie SQLite, przywracanie strumieniowane na dysk, walidacja przed zapisem; test |

### Główny wątek (code scanning i weryfikacja)

| ID | Priorytet | Ustalenie | Status | Poprawka / test |
|---|---|---|---|---|
| C-1 | Niski | `/api/calendar` i `/api/stats` bez kontroli zakresu: duży `t_to` → 500, szeroki zakres → pętla po dziesiątkach tysięcy dni | naprawione | `422 range` (kalendarz maks. 400 dni, lata ≤ 2100); test |
| C-2 | Niski | Bajt NUL w ścieżce statycznej → `ValueError`, 500 (znalezione przez testy alertu CodeQL) | naprawione | `tests/test_static.py` |
| C-3 | Niski | Katalog `secrets/` z instrukcji nie był w `.gitignore` | naprawione | `.gitignore` |
| C-4 | Info | CodeQL analizuje w C++ tylko build hosta (rdzeń, symulator, testy); kod tylko urządzeniowy (`main/`, sterowniki płytki, sieć) nie jest skanowany | backlog | build ESP-IDF w CodeQL (kompilator Xtensa GCC) |

### Alerty GitHub code scanning (CodeQL, 9 otwartych)

| Alert | Reguła | Miejsce | Ocena | Działanie |
|---|---|---|---|---|
| 1–3 | `py/path-injection` | `server/backend/gcserver/app.py` (pliki UI) | ochrona przed traversal działała (`resolve` + katalog nadrzędny), ale system plików był dotykany przed walidacją | `realpath` → sprawdzenie katalogu → dopiero dostęp; handler synchroniczny; testy traversal, symlink, NUL |
| 8–9 | `js/remote-property-injection` | `server/frontend/src/lib/store.ts` | `device_id` z sieci jako klucz zwykłego obiektu (`devices["constructor"]` zwracał funkcję) | `Map` zamiast obiektu; test |
| 7 | `cpp/world-writable-file-creation` | `simulator/main.cpp` | plik z danymi logowania powstawał z domyślnymi uprawnieniami, 0600 dopiero po zapisie | `open(…, 0600)` od początku; sprawdzone przy umask 022 |
| 4 | `cpp/cleartext-transmission` | `simulator/mqtt_client.cpp` | fałszywy alarm: symulator łączy się wyłącznie z brokerem na 127.0.0.0/8 (sprawdzany rozwiązany adres) | do odrzucenia na GitHubie („won't fix”, uzasadnienie) |
| 5–6 | `cpp/path-injection` | `simulator/main.cpp` | fałszywy alarm: ścieżka z opcji `--data` operatora, klucze ograniczone do `[A-Za-z0-9_]` | do odrzucenia na GitHubie („false positive”) |

## 4. Sprawdzone bez zastrzeżeń

- `proto` 1: JSON `mode`, strumień zdarzeń, `meta`, `boot_id` i rozszerzony `cmd_result` zachowują ochronę przed
  retained/DUP/oknem po połączeniu/starym `ts` (sonda). STOP nadal bez limitu i wykonywany przed parsowaniem.
- Tokeny API: 256 bitów z DRBG seedowanego przy starcie, w NVS tylko SHA-256, porównanie w stałym czasie, limit 4.
- Serwer: kontrola ról na każdej trasie poza health/setup/login, wszystkie wartości SQL jako parametry, CSRF (nagłówek
  + SameSite=Strict + Origin), adresy (`rest_url`, webhook, pogoda) ustawia tylko admin, polecenia startu nigdy nie są
  ponawiane ani wysyłane drugim kanałem, kopia bez sekretów usuwa tokeny sterowników, UI bez
  `dangerouslySetInnerHTML`, service worker nie zapisuje `/api/`.
- Workflowy: brak wstrzyknięć skryptów, minimalne uprawnienia per job, wydania bez cache, *Promote* tylko z `master`
  i tylko dla pre-release, pobierane narzędzia sprawdzane hashem, ESP-IDF przypięty do commitu.

## 5. Testy po poprawkach

- `GC_TEST_STRICT=1 scripts/test.sh`: wyniki w `docs/STATUS.md` (sesja 6).
- Nowe testy: firmware 3 (`test_api.cpp`, `test_mqtt.cpp`), serwer `tests/test_audit_b.py` i `tests/test_static.py`,
  UI `store.test.ts`.
- Bramka HIL: paczka z `dist/0.3.0-dev` — raport HIL-01…20 → odmowa (brak 21…23), raport HIL-01…23 → PASS,
  zmieniony plik wydania → odmowa.

## 6. Backlog z audytu

A-6 (wykrywanie protokołu po downgradzie), A-8 (blokady z hashami dla venvów), A-9 (`Origin::Api`), B-11 (ACL dla
Home Assistant z tematami poleceń per sterownik), C-4 (CodeQL dla buildu ESP-IDF). Żadne nie dotyczy bezpieczeństwa
wyjść; wszystkie po testach HIL lub przy najbliższej zmianie danego obszaru.
