# Protokół serwer ↔ sterownik (GardenControl Link, `proto` 1)

Dotyczy komunikacji GardenControl Server ze sterownikami ESP32 (i symulatorem). Uzupełnia `docs/MQTT.md` (tematy dla Home Assistant) i `docs/API.md` (REST v1). Schematy JSON: `shared/protocol/*.schema.json`. Decyzja: ADR-025.

## 1. Zasady

1. **Sterownik decyduje.** Każde polecenie serwera przechodzi przez walidację, kolejkę `CommandBus` i `SafeOutputs` sterownika. Serwer nie ma polecenia sterującego przekaźnikiem ani sposobu na obejście limitów, trybu rozbrojenia, FAULT czy UNKNOWN.
2. **Sterownik jest źródłem prawdy** o fizycznych wyjściach (`state`, `zone/<id>/state`) i o obowiązującej konfiguracji (`revision`). Serwer przechowuje projekt (desired) i ostatni stan zgłoszony (reported) — nigdy odwrotnie.
3. **Brak odtwarzania poleceń.** Polecenia nie są retained, nie są kolejkowane „na później” ani przez broker (clean session po obu stronach), ani przez serwer. Polecenie startu bez potwierdzenia nie jest ponawiane automatycznie.
4. **Addytywność.** W obrębie `proto` 1 pola są tylko dodawane; obie strony ignorują nieznane pola. Zmiana niezgodna = nowy numer `proto`.

## 2. Wersje i zgodność

| `proto` | Firmware | Kanały | Uwagi |
|---|---|---|---|
| 0 | 0.2.0 | MQTT: `availability`, `state`, `zone/…`, `program/…`, `cmd/…`, `cmd_result` | brak `meta`, `event`, tokenów API; `cmd_result` dla STOP bez `request_id`; `mode` tylko jako tekst (`disarmed`) |
| 1 | ≥ 0.3.0 | jak 0 + `meta`, `event`, rozszerzony `cmd_result`/`state`, REST z tokenem API | pełna synchronizacja konfiguracji i historii |

Wykrywanie: serwer czyta retained `B/meta` (`proto`); sterownik, który publikuje `state`, ale nie ma `meta`, jest traktowany jako `proto` 0. REST: `GET /api/v1/info` zwraca `proto` i `caps` (brak pola = 0).

Sterownik `proto` 0 jest obsługiwany przez serwer w trybie ograniczonym: podgląd stanu i polecenia przez MQTT, bez synchronizacji konfiguracji i historii (te wymagają REST z tokenem, którego 0.2.0 nie ma). Serwer nie przechowuje haseł administratora sterowników.

Home Assistant: tematy i Discovery bez zmian; nowe tematy (`meta`, `event`) są dla HA niewidoczne.

## 3. Identyfikatory

| Identyfikator | Format | Źródło i znaczenie |
|---|---|---|
| `device_id` | `^gc-[0-9a-z]{2,16}$` | sterownik: `gc-` + 3 ostatnie bajty MAC Ethernet (np. `gc-a1b2c3`); symulator: `gc-sim…`. Stały między restartami i aktualizacjami. Klucz urządzenia w serwerze. |
| `boot_id` | 16 znaków hex | losowy przy każdym starcie firmware. Zmiana = restart sterownika: serwer unieważnia oczekiwane stany i dociąga historię. |
| `request_id` | `^[A-Za-z0-9_-]{1,40}$` | nadaje serwer, unikalny: `s` + ULID (26 znaków, sortowalny czasowo). Klucz deduplikacji w sterowniku: źródło + typ polecenia + id obiektu + `request_id` (ostatnie 32 polecenia, RAM). |
| `seq` | uint32 | numer zdarzenia historii; rośnie monotonicznie także między restartami, może mieć luki (po restarcie przeskok o 128). |
| `revision` | uint32 | wersja konfiguracji sterownika; każdy zapis zwiększa o 1. |

## 4. MQTT

Baza `B = <base_topic>/<device_id>` (domyślnie `gardencontrol/gc-a1b2c3`; symulator `gardencontrol-sim/…`). Wszystkie publikacje i subskrypcje QoS1. Sterownik i serwer łączą się z clean session.

### 4.1 Sterownik → serwer

| Temat | Retain | `proto` | Treść |
|---|---|---|---|
| `B/availability` | tak | 0 | `online` po subskrypcji; LWT `offline` |
| `B/meta` | tak | 1 | `{"proto":1,"device_id","fw_version","build","board","simulated","hw_status","hil_report" (od 0.4.1, tylko przy `HIL_VALIDATED`),"boot_id","config_revision","history_last_seq","time_valid","uptime_s","api":"v1","caps":[…]}` — po każdym połączeniu, po zmianie `revision` i co 10 min |
| `B/state` | tak | 0 | jak w `docs/MQTT.md`; od `proto` 1 dodatkowo `revision` |
| `B/zone/<id>/state`, `B/program/<id>/state` | tak | 0 | jak w `docs/MQTT.md` |
| `B/event` | nie | 1 | zdarzenie historii: `{"boot_id","seq","utc","mono_ms","type","origin","zone_id"?,"program_id"?,"value"?,"code","detail"}` (pola jak w `GET history`), w kolejności `seq`, od chwili połączenia (starsze — przez REST); maks. 8 na cykl publikacji. Strumień jest „best effort” — luki uzupełnia REST |
| `B/cmd_result` | nie | 0 | `{"command","result","request_id"?}`; od `proto` 1 także `"proto":1,"boot_id","ts"` (UTC sterownika, 0 = nieznany) i `request_id` dla STOP |

`caps` (`proto` 1): `cmd_json` (polecenia JSON, także `mode`), `cmd_result_v1`, `event_stream`, `api_tokens`, `history_rest`, `config_rest`; od 0.4.0 `ota_v1`, gdy urządzenie przyjmuje aktualizację (`GET info`).

### 4.2 Serwer → sterownik

Temat `B/cmd/<polecenie>`, **retain=false**, QoS1, payload JSON ≤ 256 B:

```json
{"request_id":"s01JF3Q7Z5ZK6V4M2N8P0R9T1W","ts":1765450000,"duration_s":600}
```

| Polecenie | Pola | Uwagi |
|---|---|---|
| `stop` | `request_id`? | zawsze wykonywane: także w oknie po połączeniu, jako duplikat i bez limitu |
| `mode` | `mode` (`disarmed`/`manual`/`auto`/`service`), `request_id`, `ts` | `proto` 1; `proto` 0: payload tekstowy `disarmed`. Uzbrojenie przez MQTT tylko przy `mqtt.allow_arm=true` w sterowniku — inaczej serwer uzbraja przez REST |
| `alarms/ack_all` | `request_id`, `ts` | nie uzbraja |
| `zone/<id>/start` | `request_id`, `ts`, `duration_s`? | wymaga uzbrojonego sterownika (auto, manual albo service) |
| `zone/<id>/stop`, `program/<id>/stop` | `request_id`? | |
| `zone/<id>/duration` | `duration_s`, `request_id`? | domyślny czas ręczny |
| `program/<id>/start` | `request_id`, `ts` | |

Serwer **zawsze** wysyła `ts` (UTC serwera, który musi mieć NTP) w poleceniach startu i zmiany trybu. Sterownik odrzuca je jako `stale`, gdy `|ts − czas sterownika| > 30 s` albo czas sterownika jest nieważny.

### 4.3 Ochrona przed powtórzeniem (sterownik)

Odrzucane bez wykonania (`docs/MQTT.md`): wiadomości retained, pusty payload, start/zmiana trybu w ciągu 3 s od (re)subskrypcji (`rejected_reconnect_window`), start z flagą DUP (`rejected_duplicate`), przeterminowany `ts` (`stale`), powtórzony `request_id` (`duplicate`, bez nowej akcji), > 5 poleceń/s (poza STOP). Pamięć `request_id` jest ulotna — po restarcie sterownika ochronę przed odtworzeniem zapewnia `ts` (okno 30 s) i okno po połączeniu.

## 5. REST v1 (serwer → sterownik)

Uwierzytelnianie: `Authorization: Bearer gct_<64 hex>` — token API sterownika (`proto` 1). Nagłówek `Host` musi spełniać reguły z `docs/API.md` (adres IP, nazwa jednoczłonowa lub domena lokalna).

| Operacja | Endpoint | Użycie przez serwer |
|---|---|---|
| identyfikacja | `GET info` | `device.id` musi być równe `device_id` z MQTT (powiązanie tożsamości przy rejestracji) |
| stan (fallback) | `GET status` | co 5 s, gdy MQTT niedostępny |
| konfiguracja | `GET config`, `PUT config` | synchronizacja (rozdz. 7) |
| historia | `GET history?since=<seq>&limit=100` | synchronizacja (rozdz. 8) |
| diagnostyka | `GET diagnostics` | `history.oldest_seq` do wykrywania luk, liczniki MQTT |
| polecenia | `POST arm`, `disarm`, `stop`, `zones/{id}/start`, … | gdy MQTT niedostępny, oraz zawsze dla `arm` przy `allow_arm=false` |

Tokeny API (`proto` 1, wymagają sesji administratora — token nie może zarządzać tokenami ani hasłem):

| Metoda i ścieżka | Treść | Odpowiedź |
|---|---|---|
| `POST auth/tokens` | `{"name":"server","firmware":false}` (1–32 znaki `[A-Za-z0-9 _.-]`; `firmware` od 0.4.0) | `{"ok":true,"id":N,"name","firmware","token":"gct_…"}` — token pokazywany tylko raz; `409 token_limit` |
| `GET auth/tokens` | — | `{"tokens":[{"id","name","created_utc","firmware"}],"max":4}` |
| `POST auth/tokens/{id}/revoke` | `{}` | `{"ok":true}` |

Uprawnienie `firmware` (od 0.4.0, ADR-034) pozwala tokenowi wysłać obraz przez `POST ota` (`docs/API.md`, „Aktualizacja
firmware”). Domyślnie wyłączone; tokeny z 0.3.x go nie mają. Zapis: token bez uprawnienia w formacie `t1` (czytelnym dla
0.3.x), z uprawnieniem `t2:<id>:<utworzony>:<flagi hex>:<hash>:<nazwa>` — po powrocie do 0.3.x token z uprawnieniem
przestaje działać i trzeba go utworzyć ponownie.

Maks. 4 tokeny; w NVS tylko SHA-256 tokenu. Zmiana hasła administratora unieważnia wszystkie tokeny (serwer trzeba ponownie sparować). Token nie wygasa przy bezczynności.

## 6. Cykl życia polecenia (serwer)
![Polecenie idzie przez serwer do sterownika, a wynik wraca tą samą drogą](images/how/command.svg)

```
created → sent → ok | duplicate | rejected:<kod> | device_timeout
                 └→ unconfirmed (brak cmd_result w 5 s, brak PUBACK od brokera albo utrata połączenia)
created → failed:device_offline | failed:transport (nic nie wysłano)
```

- Kanał: MQTT, gdy sterownik jest `online` na brokerze; w przeciwnym razie REST. **Polecenie startu nigdy nie jest wysyłane drugim kanałem ani ponawiane** po pierwszej próbie — duplikat mógłby uruchomić drugi cykl po zakończeniu pierwszego. STOP idzie równocześnie przez MQTT i REST (kierunek bezpieczny, nie jest deduplikowany), także gdy sterownik jest w serwerze `offline` albo jego stan jest nieaktualny. Wystarczy połączenie serwera z brokerem lub skonfigurowany REST. Wynik podaje pierwszy kanał, który potwierdzi.
- `device_timeout` (`timeout` ze sterownika) = silnik nie podjął polecenia w 3 s, polecenie anulowane i nie wykona się później.
- `unconfirmed` = nie wiadomo, czy wykonano; serwer nie ponawia, UI pokazuje stan zgłoszony przez sterownik.
- Każde polecenie jest zapisywane w dzienniku audytu serwera (użytkownik, kanał, `request_id`, wynik, czasy).

## 7. Synchronizacja konfiguracji
![Projekt zmian trafia do sterownika tylko z aktualnym numerem wersji](images/how/config-sync.svg)

Model w serwerze dla każdego sterownika: `reported` (`revision` + JSON z `GET config`) i opcjonalny `draft` (`base_revision`, JSON, status).

1. Zmiana lokalna (WWW sterownika): `meta.config_revision` lub `state.revision` ≠ `reported.revision` → serwer pobiera `GET config`.
2. Zastosowanie projektu: `PUT config {"expected_revision": base_revision, "config": draft}`:
   - `200` → `reported` := projekt, `revision` z odpowiedzi; projekt usunięty;
   - `409 revision_conflict` → status `conflict`; serwer pobiera aktualną konfigurację i pokazuje trzy wersje (bazową, sterownika, projekt). Użytkownik odrzuca projekt albo przenosi go na nową wersję (`base_revision` := aktualna) i ponawia — **nigdy automatycznie**;
   - `409 busy` (podlewanie) → status `pending`; ponowienie automatyczne, gdy sterownik zgłosi `phase=idle`, nie częściej niż co 30 s, maks. 20 prób;
   - `422 invalid_config` → status `rejected` z listą pól.
3. Dane wyłącznie serwerowe (wydatek sekcji l/min, powierzchnia, położenie na mapie, kolor, cena wody) nie trafiają do sterownika; klucz `(device_id, zone_id)`.
4. Sekrety (hasło MQTT) nie są synchronizowane — w sterowniku są tylko do zapisu.

Zasady projektu (od serwera 0.6.0-rc.4, ADR-060):

- Projekt jest stosowany pojedynczo i w tym czasie nie można go zmienić (`apply_in_progress`).
- Zapis projektu opartego na starszej rewizji: bez `base_config` → `409 stale_base`, z `base_config` (konfiguracja, od której zaczęto edycję) → projekt w stanie `conflict`, do porównania i decyzji użytkownika.
- Przeniesienie projektu na nową wersję zostawia zmiany użytkownika, ale sekcje zmieniane tylko w panelu sterownika (`inputs`, `master`, `limits`, `network`, `mqtt`, `power_loss`, `rain`, `rs485`, `flow`) bierze ze sterownika.

## 8. Synchronizacja historii

Serwer przechowuje zdarzenia z kluczem unikalnym `(device_id, seq)` (wstawianie idempotentne) i `synced_seq` (najwyższy `seq` pobrany przez REST bez oczekującej luki).

1. Po połączeniu, po zmianie `boot_id`, po `meta.history_last_seq > synced_seq` i po wykryciu przeskoku w strumieniu `event`: `GET history?since=synced_seq&limit=100` w pętli do pustej/niepełnej strony.
2. Strumień `B/event` zapisuje zdarzenia na bieżąco; przeskok `seq` > 1 uruchamia krok 1.
3. Luka: pierwsze zdarzenie z odpowiedzi ma `seq > synced_seq + 1` → wpis w `history_gaps` (przyczyna: restart sterownika — przeskok o 128 — albo nadpisanie ringu przy długim braku synchronizacji). UI pokazuje, że historia w tym przedziale może być niepełna.
4. `utc = 0` (nieznany czas ścienny) zapisywane jako brak czasu; kolejność wg `seq`.
5. Cykle podlewania (`runs`) serwer odtwarza ze zdarzeń `zone_started` (`value` = czas planowany) i `zone_stopped` (`value` = czas faktyczny, `code` = przyczyna).

## 9. Stan oczekiwany i rzeczywisty

- **Rzeczywisty (reported):** `state`, `zone/<id>/state`, `availability`, `meta`. UI pokazuje zawsze stan zgłoszony; `output_state=unknown` nigdy jako OFF.
- **Oczekiwany (expected):** wynik ostatniego potwierdzonego polecenia (np. sekcja 3 do 12:40). Rozbieżność (oczekiwano pracy, sterownik zgłasza bezczynność bez zdarzenia stop) jest pokazywana jako ostrzeżenie. Serwer **nie** koryguje jej automatycznie. Oczekiwany stan wygasa przy zdarzeniu zatrzymania, zmianie `boot_id` lub po czasie.

## 10. Dostępność i utrata połączenia

| Stan w serwerze | Warunek |
|---|---|
| `online` | `availability=online` i świeży `state` (≤ 5 s w trakcie podlewania, ≤ 150 s w spoczynku) albo, bez MQTT, udany `GET status` ≤ 15 s temu (jedno nieudane zapytanie to jeszcze nie przerwa) |
| `degraded` | działa tylko jeden kanał (MQTT bez REST albo REST bez MQTT) |
| `offline` | LWT `offline` lub przeterminowany stan i brak odpowiedzi REST |
| `unknown` | brak jakichkolwiek danych od startu serwera |

Utrata połączenia: polecenia do sterownika `offline` są odrzucane natychmiast (`device_offline`), z wyjątkiem STOP (sekcja 6). Po powrocie: `meta` (retained) → synchronizacja historii i konfiguracji; brak odtwarzania poleceń.

Restart sterownika serwer rozpoznaje po nowym `boot_id` (losowany przy każdym starcie). Zapisane alarmy sterownika są wtedy zamykane, a zgłoszone po restarcie są nowymi alarmami z nowym powiadomieniem, bo sterownik numeruje je od 1. Gdy REST jest skonfigurowany, `boot_id` z wiadomości `meta` zachowanej w brokerze (retained) jest pomijane: może pochodzić sprzed restartu. Podczas wysyłania firmware serwer nie odpytuje sterownika.

## 11. Uwierzytelnianie i ACL

- REST: token API sterownika (rozdz. 5). Przechowywany w bazie serwera; dostęp do bazy = dostęp do sterowników → wolumen `/data` z prawami 0700, kopie zapasowe bez tokenów (opcjonalnie z nimi, jawnie).
- MQTT: osobne konta w brokerze; ACL: sterownik — publikacja i subskrypcja `B/#`; serwer — subskrypcja `<base_topic>/+/#`, publikacja `<base_topic>/+/cmd/#`; Home Assistant — według potrzeb, bez dostępu do `meta`/`event` nie traci funkcji.
- TLS w sterowniku: P1 (brak). W serwerze TLS na wejściu przez Traefik.

## 12. Limity

| Element | Limit |
|---|---|
| payload polecenia MQTT | 256 B |
| polecenia MQTT | 5/s, pula 10 (STOP poza limitem) |
| REST mutacje | 20, uzupełnianie 5/s (STOP poza limitem) |
| `PUT config` | 24 KB |
| `history` | 100 zdarzeń na stronę |
| `event` | maks. 8 zdarzeń na cykl publikacji sterownika |
| tokeny API | 4 na sterownik |
