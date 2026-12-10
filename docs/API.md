# REST API v1

Ten sam kod (`components/gc_core/src/api.cpp`, klasa `ApiRouter`) obsługuje API w firmware (esp_http_server) i w symulatorze. Wszystkie polecenia trafiają do tej samej kolejki `CommandBus` silnika — API nie ma bezpośredniego dostępu do wyjść.

- Prefiks: `/api/v1/`. Treść żądań i odpowiedzi: JSON UTF-8.
- Uwierzytelnianie: nagłówek `Authorization: Bearer <token>` (bez ciasteczek → brak wektora CSRF).
- Limity: treść ≤ 2 KB (≤ 24 KB dla `PUT config`) → `413`; polecenia mutujące: token bucket 20 żądań, uzupełnianie 5/s → `429` z `Retry-After`. `POST stop` nie podlega limitowi.
- Nagłówki: `Content-Security-Policy` (bez inline, `default-src 'self'`), `X-Content-Type-Options: nosniff`, `X-Frame-Options: DENY`, `Referrer-Policy: no-referrer`, `Cache-Control: no-store`.
- HTTP bez TLS — używać wyłącznie w zaufanym LAN/VLAN albo za reverse proxy z TLS (ADR-007).

## Błędy

Odpowiedź błędu: `{"error":"<kod>","message":"<opcjonalnie>"}`; błędy walidacji konfiguracji: `422` z `{"error":"invalid_config","fields":[{"path":"zones[0].max_s","code":"range"}]}`.

| HTTP | Kody `error` |
|---|---|
| 400 | `bad_json`, `bad_request`, `request_id_required` |
| 401 | `unauthorized` (brak/nieważny token, złe hasło) |
| 403 | `not_allowed`, `setup_closed` (okno kodu setup minęło — restart urządzenia daje nowy kod) |
| 404 | `not_found` |
| 405 | `method_not_allowed` |
| 409 | `disarmed`, `fault`, `busy`, `zone_disabled`, `program_disabled`, `already_active`, `queue_full`, `cycle_limit`, `output_unavailable`, `output_unknown`, `alarms_pending`, `outputs_not_off`, `revision_conflict`, `stale_command`, `config_invalid_state` |
| 413 | `payload_too_large` |
| 422 | `invalid_duration`, `invalid_mode`, `invalid_config`, `program_empty`, `weak_password` |
| 429 | `rate_limited` (także backoff logowania; `Retry-After` w sekundach) |
| 500 | `hal_error`, `storage_error`, `internal` |
| 501 | `not_implemented` |
| 503 | `timeout` (silnik nie odpowiedział w 3 s; STOP: 2 s) |

## Bez uwierzytelnienia

| Metoda i ścieżka | Opis |
|---|---|
| `GET info` | `device{id,fw_version,build,board,simulated,hw_status}`, `password_set`, `setup_active`, `language`, `api` |
| `POST auth/setup` | `{"code":"XXXXX-XXXXX","password":"…"}` — tylko gdy hasło nie jest ustawione; kod z konsoli USB (symulator: stdout), ważny 30 min, maks. 5 prób. Zwraca `{"token":…}` |
| `POST auth/login` | `{"password":"…"}` → `{"token":…}`; po 5 nieudanych próbach opóźnienie 1 s·2ⁿ (maks. 300 s) |
| `POST auth/logout` | unieważnia bieżący token |

Hasło: 10–64 znaków Unicode. Przechowywanie: PBKDF2-HMAC-SHA256 (10 000 iteracji, sól 16 B). Sesje: maks. 8, wygasają po 30 min bezczynności i 12 h bezwzględnie. Zmiana hasła unieważnia wszystkie sesje.

## Odczyt (token wymagany)

| Ścieżka | Zawartość |
|---|---|
| `GET status` | `device`, `version` (licznik snapshotu), `mode` (`disarmed`/`auto`/`manual`/`service`/`fault`), `armed`, `phase` (`idle`/`preopen`/`watering`/`postclose`/`gap`/`stopping`), `revision`, `uptime_s`, `time{valid,utc,local,tz}`, `current` (aktywna sekcja z `remaining_s` lub `null`), `queue`, `outputs[]{ref,role,zone_id,state,simulated,confirmation}`, `inputs[]`, `alarms`, `next_runs`, `last_stop_latency_ms` |
| `GET zones` | lista sekcji z `active`, `pending`, `queued`, `remaining_s`, `manual_duration_s`, `output_state` |
| `GET programs` | programy z krokami, dniami, godzinami, `running`, `next_run` |
| `GET alarms` | aktywne/zatrzaśnięte alarmy `{id,code,detail,severity,active,acked,latched,count,raised_utc}` |
| `GET history` | patrz niżej |
| `GET diagnostics` | urządzenie, uptime, kolejka poleceń, sesje, przyczyna resetu, latencja STOP, pamięć, sieć, MQTT, historia (`persistent`, `capacity_events`, `oldest_seq`, `newest_seq`, `dropped`, `write_errors`, `torn_records`); w symulatorze sekcja `simulator` |
| `GET config` | `{"revision":N,"config":{…},"mqtt_password_set":bool}` — bez sekretów |

`state` wyjścia: `off`, `on`, `unknown`. `confirmation`: `register_readback` (urządzenie: odczyt rejestru ekspandera — **nie** jest potwierdzeniem styków), `simulated` (symulator).

### Historia

- `GET history?since=<seq>&limit=1-200` — zdarzenia o `seq > since`, od najstarszego (odpytywanie przyrostowe).
- `GET history?before=<seq>&limit=…` — najnowsze `limit` zdarzeń starszych niż `seq` (stronicowanie wstecz).
- `GET history?limit=…` — najnowsze zdarzenia.
- Odpowiedź: `{"last_seq":N,"capacity":RAM,"persistent":bool,"events":[{seq,utc,mono_ms,type,origin,zone_id,program_id,value,code,detail}]}`.
- `seq` rośnie monotonicznie także między restartami, ale może mieć luki (po starcie numeracja przeskakuje o rozmiar kolejki zapisu). `utc = 0` oznacza nieznany czas ścienny.

## Polecenia (token wymagany)

| Metoda i ścieżka | Treść | Uwagi |
|---|---|---|
| `POST stop` | `{}` | STOP ALL: czyści kolejkę, wyłącza wszystko, rozbraja. Priorytetowy, poza limitem i kolejką; czeka do 2 s. Zwraca `{"ok":true,"latency_ms":N}` |
| `POST arm` | `{"mode":"auto"\|"manual"\|"service"}` | `409 alarms_pending`, gdy są niepotwierdzone alarmy; `409 outputs_not_off`, gdy stan wyjść nieznany |
| `POST disarm` | `{}` | zatrzymuje pracę i rozbraja |
| `POST alarms/ack_all`, `POST alarms/{id}/ack` | `{}` | potwierdzenie nie uzbraja systemu |
| `POST zones/{id}/start` | `{"request_id":"…","duration_s":N?}` | `request_id` (1–40 znaków `[A-Za-z0-9_-]`) wymagany; powtórzony `request_id` zwraca poprzedni wynik bez nowej akcji (`"duplicate":true`). Czas 1 s … `max_s` sekcji. Start aktywnej/zakolejkowanej sekcji → `409 already_active` (nie przedłuża czasu) |
| `POST zones/{id}/stop` | `{}` | |
| `POST zones/{id}/duration` | `{"duration_s":N}` | domyślny czas ręczny (encja `number` w HA) |
| `POST programs/{id}/start` | `{"request_id":"…"}` | |
| `POST programs/{id}/stop` | `{}` | |
| `POST auth/password` | `{"current":"…","new":"…"}` | unieważnia wszystkie sesje |
| `PUT config` | `{"expected_revision":N,"config":{…}}` | walidacja atomowa; `409 revision_conflict`; `409 busy` w trakcie podlewania; zapis A/B z CRC |
| `POST config/reset` | `{"confirm":"RESET","expected_revision":N}` | przywraca bezpieczną konfigurację domyślną (nie usuwa hasła administratora) |
| `POST secrets/mqtt` | `{"password":"…"}` | hasło MQTT tylko do zapisu (pusty ciąg usuwa) |

Odpowiedź polecenia: `{"ok":true,…}` lub błąd z tabeli powyżej.

## Symulator (`/api/v1/sim/*`)

Dostępne wyłącznie w symulatorze (w firmware `404`), wymagają tokenu:

- `POST sim/input {"channel":1-16,"active":bool}` — stan wejścia cyfrowego.
- `POST sim/fault {"fault":"write"|"read"|"stick"|"register"|"inputs"|"clear","channel":N}` — wstrzykiwanie awarii sterownika wyjść/wejść. Przy `--modbus` dla kanałów > 8 awaria dotyczy całego modułu: `write` = moduł nie odpowiada (timeouty), `read` = błędy CRC, `stick`/`register` = moduł potwierdza zapis bez przełączenia.
- `POST sim/time {"advance_s":N,"valid":bool}` — przesunięcie czasu / unieważnienie zegara.
- `POST sim/reboot {}` — symulowany restart (rdzeń startuje ponownie, zawsze rozbrojony).

## Przykład (symulator)

```bash
B=http://127.0.0.1:18080/api/v1
TOK=$(curl -s -X POST $B/auth/login -d '{"password":"…"}' | python3 -c 'import sys,json;print(json.load(sys.stdin)["token"])')
curl -s -X POST -H "Authorization: Bearer $TOK" $B/arm -d '{"mode":"manual"}'
curl -s -X POST -H "Authorization: Bearer $TOK" $B/zones/1/start -d '{"request_id":"r-001","duration_s":60}'
curl -s -X POST -H "Authorization: Bearer $TOK" $B/stop -d '{}'
```
