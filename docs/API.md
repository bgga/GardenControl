# REST API v1

Ten sam kod (`components/gc_core/src/api.cpp`, klasa `ApiRouter`) obsługuje API w firmware (esp_http_server) i w symulatorze. Wszystkie polecenia trafiają do tej samej kolejki `CommandBus` silnika — API nie ma bezpośredniego dostępu do wyjść.

- Prefiks: `/api/v1/`. Treść żądań i odpowiedzi: JSON UTF-8.
- Uwierzytelnianie: nagłówek `Authorization: Bearer <token>` (bez ciasteczek → brak wektora CSRF).
- Żądania `POST`/`PUT` z niepustą treścią muszą mieć `Content-Type: application/json` → inaczej `415` (od v0.2.0; zwykły formularz HTML z innej strony nie może wysłać takiego żądania bez CORS preflight).
- `Host` musi być adresem IP (IPv4 lub IPv6 w nawiasach), `localhost`, nazwą jednoczłonową (np. `gardencontrol`) albo nazwą w domenie `.local`, `.lan`, `.home`, `.home.arpa`, `.internal`, `.localdomain` → inaczej `403 forbidden_host` (ochrona przed DNS rebinding). Nagłówek `Origin`, jeśli obecny, musi wskazywać ten sam host → inaczej `403 forbidden_origin`. Reverse proxy musi przekazywać oryginalny `Host` z jednej z tych postaci.
- Limity: treść ≤ 2 KB (dla `PUT config`: konfiguracja do 24 KB i 256 B na resztę żądania) → `413`; dokument JSON maks. 4096 wartości i głębokość 16, bez znaków NUL → `400 bad_json`; polecenia mutujące: token bucket 20 żądań, uzupełnianie 5/s → `429` z `Retry-After`. `POST stop` nie podlega limitowi.
- Nagłówki: `Content-Security-Policy` (bez inline, `default-src 'self'`), `X-Content-Type-Options: nosniff`, `X-Frame-Options: DENY`, `Referrer-Policy: no-referrer`, `Cache-Control: no-store`.
- HTTP bez TLS — używać wyłącznie w zaufanym LAN/VLAN albo za reverse proxy z TLS (ADR-007).

## Błędy

Odpowiedź błędu: `{"error":"<kod>","message":"<opcjonalnie>"}`; błędy walidacji konfiguracji: `422` z `{"error":"invalid_config","fields":[{"path":"zones[0].max_s","code":"range"}]}`.

| HTTP | Kody `error` |
|---|---|
| 400 | `bad_json`, `bad_request`, `request_id_required`, `confirmation_required`, `ota_incomplete` |
| 401 | `unauthorized` (brak/nieważny token, złe hasło) |
| 403 | `not_allowed`, `session_required` (token API zamiast sesji hasła), `setup_closed` (okno kodu setup minęło — restart urządzenia daje nowy kod), `forbidden_host`, `forbidden_origin` |
| 404 | `not_found` |
| 405 | `method_not_allowed` |
| 409 | `disarmed`, `fault`, `busy` (także: poprzednie polecenie wyjścia zdalnego jeszcze niepotwierdzone), `zone_disabled`, `program_disabled`, `already_active`, `queue_full`, `cycle_limit`, `output_unavailable`, `output_unknown`, `alarms_pending`, `outputs_not_off`, `revision_conflict`, `stale_command`, `stop_input_active` (wejście STOP aktywne lub nieczytelne), `cancelled_by_stop` (polecenie było w kolejce, gdy przyszedł STOP — nie zostało wykonane), `must_disarm`, `maintenance` (od 0.4.0: aktualizacja firmware), `service_mode_required` (od 0.5.0: szybki test tylko w trybie serwisowym), `no_zones` (od 0.5.0: brak włączonych sekcji do testu) |
| 408 | `ota_timeout` (od 0.4.0) |
| 413 | `payload_too_large` |
| 415 | `unsupported_media_type` (brak `Content-Type: application/json`; przy aktualizacji firmware: `application/octet-stream`) |
| 422 | `invalid_duration`, `invalid_mode`, `invalid_config`, `program_empty`, `weak_password`, `ota_wrong_image`, `ota_not_gardencontrol`, `ota_sha256_mismatch`, `ota_image_invalid` |
| 429 | `rate_limited` (także backoff logowania; `Retry-After` w sekundach) |
| 500 | `hal_error`, `storage_error`, `ota_write_failed`, `ota_unavailable`, `internal` |
| 501 | `not_implemented` |
| 503 | `timeout` (silnik nie podjął polecenia w 3 s — polecenie jest wtedy anulowane i **nie** wykona się później; STOP: 2 s) |

`internal` (od 0.6.0-rc.6): zabrakło pamięci przy zapisie konfiguracji; działa nadal poprzednia.

Kody walidacji konfiguracji (`fields[].code`): `required`, `type`, `range`, `length`, `format`, `empty`, `json`, `unsupported`, `duplicate`, `too_many`, `too_large`, `unknown_ref` (nieistniejące wyjście, sekcja lub wejście), `less_than_zone_max`, `exceeds_cycle_limit` (suma czasów programu po korekcie — od 0.5.0 w miesiącu z najwyższym procentem — + przerwy + wyprzedzenie/opóźnienie zaworu głównego > `cycle_max_s`), `remote_requires_local_master` (sekcja na wyjściu zdalnym Modbus wymaga włączonego zaworu głównego na wyjściu lokalnym), `too_many_cycles` (od 0.5.0: przebieg programu z cyklami Cycle & Soak nie mieści się w kolejce 32 pozycji). Od 0.5.0 `exceeds_cycle_limit` liczy przerwę przed każdym cyklem. `too_large` z pustą ścieżką (od 0.6.0-rc.5 przed zastosowaniem): konfiguracja po zapisaniu miałaby ponad 24 KB. Kody czujników: „Czujniki na modułach RS485”.

## Bez uwierzytelnienia

| Metoda i ścieżka | Opis |
|---|---|
| `GET info` | `device{id,fw_version,build,board,simulated,hw_status}` (`hw_status`: `UNVERIFIED_HARDWARE`, od 0.4.1 `HIL_VALIDATED` z polem `hil_report` — wersja raportu HIL, także próbna, np. `0.5.0-rc.7`, ADR-037/051; `BENCH_TEST`, `SIMULATOR`), `password_set`, `setup_active`, `language`, `api`; od 0.3.0: `proto` (wersja protokołu serwer↔sterownik, `docs/PROTOCOL.md`), `caps`, `boot_id` (losowy przy każdym starcie) |
| `POST auth/setup` | `{"code":"XXXXX-XXXXX","password":"…"}` — tylko gdy hasło nie jest ustawione; kod z konsoli USB (symulator: stdout), ważny 30 min, maks. 5 prób. Zwraca `{"token":…}` |
| `POST auth/login` | `{"password":"…"}` → `{"token":…}`; po 5 nieudanych próbach opóźnienie 1 s·2ⁿ (maks. 300 s) |
| `POST auth/logout` | unieważnia bieżący token |

Tokeny API dla GardenControl Server (od 0.3.0, `docs/PROTOCOL.md`): `Authorization: Bearer gct_<64 hex>`. Token działa jak sesja administratora, ale **nie** pozwala na `auth/password`, `auth/tokens*` ani `secrets/mqtt` (`403 not_allowed`). Nie może też zmienić sekcji konfiguracji istotnych dla bezpieczeństwa — `inputs` (wejścia STOP i deszczu), `master`, `limits`, `network`, `mqtt`, `power_loss` (od 0.5.0), `rain` i `rs485` (od 0.6.0) — ani wykonać `config/reset`: `PUT config` z tokenem musi przesłać te sekcje bez zmian, inaczej `403 session_required` (komunikat wymienia zmienione sekcje). Ich zmiana wymaga lokalnej sesji (hasła). Nie wygasa przy bezczynności; zmiana hasła unieważnia wszystkie tokeny, a utrata zapisu hasła (ponowny `auth/setup`) usuwa je. Zarządzanie wymaga sesji (hasła):

| Metoda i ścieżka | Treść | Odpowiedź |
|---|---|---|
| `GET auth/tokens` | — | `{"tokens":[{"id","name","created_utc","firmware"}],"max":4}` |
| `POST auth/tokens` | `{"name":"server","firmware":false}` (1–32 znaki `[A-Za-z0-9 _.-]`; `firmware` opcjonalne, od 0.4.0) | `{"ok":true,"id","name","firmware","token"}` — token widoczny tylko raz; `409 token_limit` przy 4 tokenach |
| `POST auth/tokens/{id}/revoke` | `{}` | `{"ok":true}`; `404` dla nieznanego id |

W NVS przechowywany jest wyłącznie SHA-256 tokenu; uszkodzony zapis nie daje dostępu nikomu.

Hasło: 10–64 znaków Unicode. Przechowywanie: PBKDF2-HMAC-SHA256 (10 000 iteracji, sól 16 B). Sesje: maks. 8, wygasają po 30 min bezczynności i 12 h bezwzględnie. Zmiana hasła unieważnia wszystkie sesje.

## Odczyt (token wymagany)

| Ścieżka | Zawartość |
|---|---|
| `GET status` | `device`, `boot_id` (od 0.3.0), `version` (licznik snapshotu), `mode` (`disarmed`/`auto`/`manual`/`service`/`fault`), `armed`, `maintenance` (od 0.4.0: trwa aktualizacja firmware — uzbrojenie i zmiana konfiguracji odrzucane), `phase` (`idle`/`preopen`/`watering`/`gap`/`postclose`, od 0.5.0 `soak` — patrz „Cycle & Soak”), `revision`, `uptime_s`, `time{valid,utc,local,tz}`, `current` (aktywna sekcja z `remaining_s` lub `null`), `queue` (pozycje jak `current` bez czasu; od 0.5.0 `cycle`/`cycles` przy Cycle & Soak i `test:true` w szybkim teście), `service_test` (od 0.5.0: `{total,done,duration_s}` w trakcie szybkiego testu, inaczej `null`), `phase_remaining_s`, `outputs[]{ref,role,zone_id,state,simulated,confirmation}`, `inputs[]`, `alarms`, `alarms_blocking`, `next_runs[]{program_id,utc}`, `stats{last_stop_latency_ms,commands_ok,commands_rejected}`, `signals{led,color,blink,brightness_pct,buzzer,quiet,simulated}` (od 0.3.0, patrz „Sygnalizacja”), `boot{reset_reason,reset_abnormal,config_loaded,config_corrupt,rearm_pending,resume_pending,resume_until}` (trzy ostatnie od 0.5.0, patrz „Po zaniku zasilania”) |
| `GET zones` | lista sekcji z `active`, `pending`, `queued`, `remaining_s`, `manual_duration_s`, `output_state` |
| `GET programs` | programy z krokami, dniami, godzinami, `running`, `next_run` |
| `GET alarms` | aktywne/zatrzaśnięte alarmy `{id,code,detail,severity,active,acked,latched,count,raised_utc}` (`latched` od v0.2.0) |
| `GET history` | patrz niżej |
| `GET diagnostics` | urządzenie, uptime, kolejka poleceń, sesje, przyczyna resetu, latencja STOP, pamięć, sieć, MQTT (od 0.5.0 także `outbox_deleted` i `publish_lost`, `docs/MQTT.md`), historia (`persistent`, `capacity_events`, `oldest_seq`, `newest_seq`, `dropped`, `write_errors`, `torn_records`); sprzęt (`hardware`, m.in. `status_led_ok`, `buzzer_ok`, `signal_errors` od 0.3.0); w symulatorze sekcja `simulator` (m.in. `buzzer_beeps`) |
| `GET usage` | od 0.5.0: liczniki eksploatacyjne, patrz „Liczniki eksploatacyjne” |
| `GET rs485` | od 0.6.0: stan magistrali RS485, odczyty modułów i wynik wyszukiwania, patrz „RS485” |
| `GET status` → `flow` | od 0.7.0: przepływomierz, tylko gdy włączony, patrz „Przepływomierz” |
| `GET display` | od 0.6.0: stan wyświetlacza i bieżący obraz, patrz „Wyświetlacz OLED” |
| `GET config` | `{"revision":N,"config":{…},"secrets":{"mqtt_password_set":bool,"wifi_password_set":bool},"inventory":{"outputs":[{id,channels,simulated,remote}],"inputs":N},"hard_limits":{hard_zone_max_s,hard_cycle_max_s,hard_gap_max_s,hard_service_max_s,max_zones,max_programs,max_steps,max_start_times,max_sensors}}` — bez sekretów; od 0.6.0-rc.5 także `sensor_types`, patrz „Czujniki na modułach RS485” |

`state` wyjścia: `off`, `on`, `unknown`. `confirmation`: `register_only` (urządzenie: odczyt rejestru ekspandera — **nie** jest potwierdzeniem styków), `simulated` (symulator).

Format programu (`config.programs[]`): `{id,name,enabled,weekdays:[1-7] (1 = poniedziałek … 7 = niedziela),start_times:["HH:MM"],steps:[{zone_id,duration_s}],interleave}` (`interleave` od 0.5.0, domyślnie `true`); sekcja (`config.zones[]`) od 0.5.0 ma też `cycle_s` i `soak_s` — dokładne pola i zakresy: `config_from_json` w `components/gc_core/src/config.cpp`. Wstrzymanie przez deszcz dotyczy wszystkich startów z harmonogramu (wejście z funkcją `rain`); przy nieczytelnym czujniku start jest pomijany (`rain_unknown`).

### Dni podlewania, okres w roku i korekty (od 0.5.0-rc.6, ADR-047/048)
![Czas z programu mnożony przez korektę ogrodu, miesiąca i sekcji](images/how/adjustment.svg)

| Pole | Znaczenie |
|---|---|
| `programs[].day_rule` | `weekdays` (domyślnie, pole `weekdays`), `interval`, `odd`, `even` (dzień miesiąca); poza `weekdays` pole `weekdays` jest pomijane |
| `programs[].interval_days`, `interval_start` | dla `interval`: co ile dni (2–30) i pierwszy dzień podlewania `"RRRR-MM-DD"` (lata 2000–2099); wcześniej program nie startuje |
| `programs[].season_from`, `season_to` | okres w roku `"MM-DD"`, oba końce włącznie, co roku; oba puste = cały rok; początek późniejszy niż koniec = okres przez Nowy Rok. Dotyczy harmonogramu, nie `programs/{id}/start` |
| `adjust_pct` | korekta globalna 0–200% |
| `adjust_monthly` | `{enabled,pct:[12]}` — korekta według miesiąca startu przebiegu (styczeń … grudzień), 0–200% |
| `zones[].adjust_pct` | korekta sekcji 0–200%, domyślnie 100 |

Czas kroku = `duration_s` × globalna × miesiąc × sekcja, najwyżej `max_s` sekcji. 0% pomija krok (`step_skipped_adjust`),
obcięcie do `max_s` daje `step_clamped_max`; `detail` = korekta łączna. Bez ważnego czasu miesiąc liczy się jako 100%
(`adjust_month_unknown`). Ręczny start sekcji i szybki test podlewają bez korekt. `next_runs` sięga 366 dni naprzód.

### Sygnalizacja (dioda RGB i brzęczyk, od 0.3.0)
![Kolory i sposób migania diody oraz dźwięki brzęczyka](images/how/signals.svg)

Tylko informacyjna (ADR-030): nie steruje wyjściami i nie zastępuje alarmów. `GET status` zwraca stan, który firmware **wysyła** do diody (nie jest to pomiar):

| Pole | Znaczenie |
|---|---|
| `led` | `boot`, `disarmed` (żółta), `manual_idle` (fioletowa: tryb ręczny, bezczynny), `service_idle` (turkusowa: serwis, bezczynny) — do 0.5.0-rc.3 te trzy stany były jednym `standby` (żółta); `auto_idle` (zielona), `watering` (niebieska: trwa sekwencja zaworów), `warning` (czerwona, wolne miganie: niepotwierdzone ostrzeżenie), `fault` (czerwona, szybkie miganie: FAULT lub niepotwierdzony alarm krytyczny), `stop` (czerwona przez 2 s po STOP ALL), `armed` (zielona, szybkie miganie przez 2 s: uzbrojono przyciskiem) i `arm_refused` (czerwona, szybkie miganie przez 2 s: przycisk, odmowa uzbrojenia), `test`, `off` (dioda wyłączona) |
| `color` | kolor stanu w pełnej skali, `#rrggbb` |
| `blink` | `none`, `slow` (1 s / 1 s), `fast` (250 ms / 250 ms), `breathe` (od 0.4.0: płynna pulsacja 20–100 % jasności, okres 4 s; tylko `disarmed`, `manual_idle`, `service_idle`, `auto_idle`, `watering` przy `led_breathe`, nie w ciszy nocnej) |
| `brightness_pct` | jasność w tej chwili (w ciszy nocnej `led_night_pct`; test co najmniej 20 %) |
| `buzzer` | czy brzęczyk w tej chwili gra |
| `quiet` | trwa cisza nocna (wymaga ważnego czasu) |
| `simulated` | `true` w symulatorze |

Konfiguracja (`config.signals`, brak sekcji = wartości domyślne): `{led_enabled:true, led_brightness_pct:15 (1–100), led_night_pct:3 (0–100, 0 = zgaszona w nocy), led_breathe:false (od 0.4.0: pulsacja w stanach spokojnych), buzzer_enabled:true, beep_stop:true, beep_arm:true (przycisk uzbrojenia), beep_fault:true, beep_watering:false, quiet_enabled:true, quiet_start:"22:00", quiet_end:"07:00"}`. Przy włączonej ciszy początek i koniec muszą się różnić (`signals.quiet_end: same_as_start`). Sekcja nie jest chroniona przed tokenem API (nie wpływa na bezpieczeństwo).

Sygnały dźwiękowe: potwierdzenie STOP ALL (400 ms, także w ciszy nocnej; nie dla zatrzymań wewnętrznych `system`), przycisk uzbrojenia (uzbrojono: 100 ms i 400 ms, odmowa: 2 × 400 ms, także w ciszy nocnej), nowy niepotwierdzony alarm krytyczny (3 × 150 ms, powtarzane co 10 min do potwierdzenia; potwierdzenie wycisza), start (2 × 80 ms) i koniec (80 ms) podlewania, gdy `beep_watering`. Cisza nocna wycisza alarmy i sygnały podlewania oraz przyciemnia diodę.

### Wyświetlacz OLED (od 0.6.0, ADR-061)

Tylko pokazuje stan. `GET display`: `state` (`off`, `ok`, `error`), `chip`, `address` (7-bitowy adres I2C, 0 = nieznany), `screen`
(nazwa ekranu), `asleep`, `brightness_pct`, `errors` (nieudane próby), `starts` (udane inicjalizacje), `width` 128, `height` 64, `frame`,
`simulated`. `frame` to 1024 bajty szesnastkowo: 8 stron po 128 kolumn, bit 0 każdego bajtu to górny piksel.
`GET diagnostics` podaje `display_stack_min_free`.

Konfiguracja (`config.display`, brak sekcji = wartości domyślne): `enabled` (`false`), `chip` (`sh1106` lub `ssd1306`), `address` (0 = wykryj,
60 = 0x3C, 61 = 0x3D), `rotate`, `brightness_pct` (1–100, 60), `night_pct` (0–100, 5), `night_dim` (`true`; cisza nocna z `signals`),
`page_s` (3–60, 8), `off_min` (0–240, 5; 0 = nie wygaszaj), `watering` (`time`, `queue`, `alternate`), `soak`, `rain`, `disarmed` (ekrany
zdarzeń, `true`), `sensor` (id czujnika, 0 = pierwszy), `pages` (kolejność ekranów w spoczynku): lista `{page,enabled}`, `page` z `next`,
`sensor`, `upcoming`, `clock`, `info`, `sensors`, `zones`, `last`, `inputs`, `adjust`. Pominięte ekrany są dopisywane na końcu jako wyłączone.
W symulatorze `POST sim/display {"online":false}` udaje odłączony wyświetlacz.

### Wejścia cyfrowe i przycisk uzbrojenia (`arm` od 0.5.0, ADR-045)

`config.inputs[]` (sekcja chroniona: tylko sesja hasła): `{channel,name,enabled,invert,debounce_ms (0–10000),function}`;
`function`: `none`, `rain` (czujnik deszczu), `stop` (przycisk STOP), `arm` (przycisk uzbrojenia).

- `arm`: przytrzymanie przez 1 s (po filtrze `debounce_ms`) przełącza sterownik w tryb `auto`, na tych samych
  warunkach co `POST arm` (brak FAULT i blokujących alarmów, wejście STOP zwolnione, wyjścia potwierdzone OFF, brak
  aktualizacji firmware). Z trybu ręcznego przechodzi bez przerywania podlewania; w serwisie odmawia w trakcie pracy
  sekcji. Jedna próba na wciśnięcie. Przycisk nie potwierdza alarmów i nie rozbraja — do tego służy STOP.
- Liczy się tylko wciśnięcie ze znanego stanu zwolnionego: przycisk aktywny przy starcie, po błędzie odczytu albo
  w chwili przypisania funkcji nie uzbraja. STOP (wejście, panel, MQTT) anuluje trwające przytrzymanie.
- Tylko styk NO: `invert:true` przy `arm` → `inputs[i].invert: arm_requires_no` (przerwany przewód styku NC wyglądałby
  jak wciśnięcie).
- Historia (źródło `input`): `mode_changed`/`auto`, `info`/`arm_button` (`already_armed`) albo `command_rejected`
  z kodem przyczyny i `detail` = `arm_button`. Sygnalizacja: patrz wyżej (`armed`, `arm_refused`).

### Deszcz w trakcie programu (od 0.6.0-rc.2, ADR-053)

Konfiguracja `config.rain` (sekcja chroniona: tylko sesja hasła; brak sekcji = wartości domyślne):
`{interrupt:true, delay_s:60 (10–600)}`. Gdy wejście z funkcją `rain` jest aktywne bez przerwy przez `delay_s`, kończą się
wszystkie przebiegi uruchomione z harmonogramu, także czekające w kolejce. Sekcja i zawór główny zamykają się jak po
normalnym końcu, tryb się nie zmienia, alarmu nie ma, przebieg nie jest wznawiany. Uruchomione ręcznie ignorują deszcz,
a nieczytelny czujnik niczego nie przerywa. Start z harmonogramu w deszczu jest pomijany niezależnie od tej opcji.

- `GET status` → `rain{configured, active, interrupt_in_s?}`; `interrupt_in_s` (sekundy do przerwania) pojawia się, gdy pada
  i trwa przebieg z harmonogramu.
- Historia: `zone_stopped` i `program_finished` z kodem `rain` (źródło `schedule`).

### Po zaniku zasilania (od 0.5.0, ADR-040)

Konfiguracja `config.power_loss` (sekcja chroniona: tylko sesja hasła; brak sekcji = wartości domyślne):
`{rearm:false, resume:false, resume_window_min:60 (5–240)}`. `resume` wymaga `rearm` (`power_loss.resume:
requires_rearm`).

- `rearm`: po resecie `poweron` lub `brownout` (na ESP32-S3 także przycisk RESET/EN) sterownik wraca do trybu
  `auto` albo `manual`, w którym był, jeżeli konfiguracja ma tę samą rewizję, nie ma FAULT ani blokujących alarmów,
  wejście STOP jest zwolnione, a wyjścia potwierdzone OFF. Czeka na ustabilizowane wejścia (do 12 s). Po innym
  resecie (`sw`, `panic`, watchdog, `usb`, `sim_reboot`), z `service`, z FAULT albo po rozbrojeniu — `disarmed`.
- `resume`: dokańcza przebieg przerwany resetem: pozostały czas sekcji (zapis postępu co 30 s, więc do 30 s
  nadmiaru; reszta poniżej 10 s pominięta) i dalsze kroki z kolejki, z tym samym źródłem. Tylko przy znanym czasie
  i gdy od zapisu postępu minęło ≤ `resume_window_min`; bez czasu czeka (SNTP), a po upływie okna od startu
  przepada. Przepada też po STOP/rozbrojeniu, FAULT, zmianie konfiguracji, gdy coś już podlewa, przy deszczu
  (tylko przebieg z harmonogramu), przy limicie cyklu i po 3 wznowieniach tego samego przebiegu.
- `GET status` → `boot.rearm_pending`, `boot.resume_pending`, `boot.resume_until` (UTC, najpóźniejsze wznowienie;
  `null` gdy nie czeka albo czas przerwania nieznany).
- Historia: `zone_stopped`/`interrupted` (`detail` = przyczyna resetu, `value` = sekundy z ostatniego zapisu
  postępu) i `program_finished`/`interrupted` — zawsze, także przy wyłączonych opcjach; `info` z kodem
  `power_rearmed` (`detail` = tryb), `power_rearm_skipped` / `power_resume_skipped` (`detail` = przyczyna, np.
  `config_changed`, `fault`, `stop_input_active`, `stopped`, `disarmed`, `time_unknown`, `expired`, `rain`, `too_many_restarts`)
  i `power_resumed` (`value` = opóźnienie w sekundach, `detail` = liczba kroków).

### Cycle & Soak (od 0.5.0, ADR-042)
![Porównanie: bez cykli 40 minut, z cyklami 60 minut, z cyklami i przeplataniem 40 minut](images/how/cycle-soak.svg)

- Sekcja: `cycle_s` — najdłuższy cykl podlewania (0 = wyłączone, inaczej 60 s … `max_s`), `soak_s` — minimalne
  wsiąkanie między cyklami tej sekcji (0–14400 s; przy włączonym `cycle_s` co najmniej 60 s). Program: `interleave`
  (domyślnie `true`). Brak pól (starsza konfiguracja) = bez Cycle & Soak.
- Dotyczy przebiegów programów (harmonogram, `programs/{id}/start`), nie ręcznego startu sekcji ani szybkiego testu.
  Czas kroku po korektach jest dzielony na `ceil(czas / cycle_s)` równych cykli (pierwsze o 1 s dłuższe
  przy reszcie); każdy cykl to pozycja kolejki (`queue[].cycle`, `queue[].cycles`).
- Bez przeplatania kroki idą po kolei, a kolejny cykl czeka do końca wsiąkania. Z przeplataniem rusza pierwsza
  pozycja przebiegu, której sekcja skończyła wsiąkanie (cykle jednej sekcji zachowują kolejność). Przebiegi się nie
  mieszają: ręczny start zakolejkowany za programem czeka na jego koniec.
- Gdy nic nie może podlewać: zawór główny zamyka się po `lag_s`, `phase` = `soak`, `phase_remaining_s` = czas do
  najbliższego cyklu. W tej fazie `PUT config` i zmiana trybu na serwisowy dają `409 busy`; STOP czyści przebieg.
- Historia: `zone_started` z `detail` `cycle K/N`, `program_queued` z `detail` `N steps M cycles`; jeden
  `program_started` i jeden `program_finished` na przebieg. Od 0.6.0-rc.6 także wtedy, gdy ostatnią sekcję zatrzymano przed startem
  (`stopped`) albo pominięto (`skipped_unavailable`, `skipped_output_unavailable`).

### Szybki test sekcji (od 0.5.0, ADR-041)

- `POST service/test` `{"request_id":"…","duration_s":N?}` — tylko w trybie `service` (`409 service_mode_required`),
  gdy nic nie podlewa ani nie czeka (`409 busy`); `duration_s` 1…`limits.service_max_s` (domyślnie 10;
  `422 invalid_duration`). Każda włączona sekcja w kolejności konfiguracji na `min(duration_s, max_s)`, **bez**
  przerwy `gap_s` między sekcjami testu; kolejna włącza się po potwierdzonym wyłączeniu poprzedniej (break-before-make),
  zawór główny otwarty do końca. `409 no_zones` bez włączonych sekcji, `409 output_unknown`/`output_unavailable`
  przy niepewnym wyjściu. Odpowiedź: `value` = liczba sekcji.
- `POST service/test/stop` `{}` — kończy test, tryb serwisowy zostaje (bez testu: nic nie robi). STOP ALL też kończy
  test (i rozbraja). W trakcie testu ręczny start sekcji → `409 busy`.
- `GET status` → `service_test{total,done,duration_s}`; historia: `info` `service_test_started` (`value` = sekcje,
  `detail` = czas), `zone_started` z kodem `test`, `info` `service_test_finished` (`value` = sekcje ukończone,
  `detail` = `completed`, `stopped`, `stop_all` albo `fault`).

### Liczniki eksploatacyjne (od 0.5.0, ADR-043)

- `GET usage` → `{"outputs":[{ref,role,zone_id?,on,count,on_s,since_utc}],"zones":[{zone_id,name,configured,count,
  on_s,since_utc}],"master":{configured,count,on_s,since_utc}|null,"restored":bool,"persistent":bool}`. `outputs` —
  wszystkie kanały w kolejności (przekaźnik: `count` = załączenia); `zones` — sekcje z konfiguracji, potem usunięte
  sekcje, które mają liczniki (`configured:false`; sekcja = zawór: `count` = otwarcia); `master` — zawór główny.
  `on_s` obejmuje trwające załączenie; `since_utc` = początek liczenia (`null` = jeszcze nie liczono albo przed
  ustaleniem czasu). `restored` — liczniki wczytane z NVS przy starcie, `persistent` — urządzenie je zapisuje.
- Liczone są polecenia firmware (wejście w stan ON i czas do wyjścia z niego, także do UNKNOWN) — nie pomiar styków.
  Sekcja przeniesiona na inne wyjście zachowuje swój licznik, przekaźnik swój.
- Zapis w NVS (`op_counters`) najwyżej raz na 60 s po zmianie: po zaniku zasilania może brakować ostatniej minuty
  i czasu trwającego podlewania.
- `POST usage/reset` `{"target":"all"|"output"|"zone"|"master","ref":"local:1"?,"zone_id":N?}` — tylko sesja hasła
  (`403 session_required` dla tokenu API); `404 not_found` dla licznika, którego nie ma; zdarzenie `info`
  `usage_reset`.

### RS485 (od 0.6.0, ADR-052)

Konfiguracja `config.rs485` (sekcja chroniona: tylko sesja hasła; brak sekcji = magistrala wyłączona), działa bez restartu:
`{enabled:false, baud:9600, parity:"none"|"even"|"odd", modules:[{address:1-247, name, type:"analog8", enabled}]}`.
`baud`: 4800, 9600, 19200, 38400, 57600 lub 115200; zawsze 8 bitów danych i 1 bit stopu. Najwyżej 8 modułów, adresy bez
powtórzeń. `analog8` to Waveshare Modbus RTU Analog Input 8CH. Odpytywanie
i wyszukiwanie wysyłają tylko odczyty (FC03, FC04); jedyny zapis to adres modułu (`rs485/assign`).

- `GET rs485` → `{"bus":"off"|"starting"|"ok"|"port_error","simulated","baud","parity","echo","stats":{requests,ok,
  timeouts,crc_errors,bad_replies,exceptions},"modules":[{address,name,type,enabled,online,version,failed_polls,age_ms?,
  channels?:[{value,range?,unit?}]}],"scan":{state:"idle"|"running"|"done",first,last,next,garbled,found:[{address,
  type:"analog8"|"unknown",version}]}}`. Ta sama treść jest w `GET diagnostics` → `rs485`.
- `age_ms` i `channels` pojawiają się po pierwszym odczycie i zostają po utracie modułu (`online:false` po 3 nieudanych
  odczytach) — o aktualności decyduje `online` i `age_ms`. `range` to kod z modułu (0–4), `unit`: `mV`, `uA` albo `raw`;
  bez nich zakres nie został jeszcze odczytany. `version` × 0,01 = wersja oprogramowania modułu, `0` = nieznana.
- `stats` liczy odpytywanie modułów z listy, bez wyszukiwania. `echo:true`: układ RS485 zwraca własne ramki (pomijane).
- `POST rs485/scan` sprawdza adresy `first`…`last` (domyślnie 1–247, przy 9600 b/s do ok. 40 s); postęp w `GET rs485`.
  `409 rs485_disabled` — magistrala wyłączona lub błąd portu, `409 rs485_busy` — wyszukiwanie trwa. `garbled` to liczba
  adresów z nieczytelną odpowiedzią (zła prędkość, zakłócenia, dwa moduły o tym samym adresie).
- `POST rs485/assign` `{"address":1-247}` (od 0.6.0-rc.4, ADR-056, tylko sesja hasła): przenosi moduł `analog8` spod podanego
  adresu na najniższy wolny od 2, w tle. Wynik w `GET rs485` → `"assign":{state:"idle"|"running"|"done"|"failed",from,to?,
  error?}`. Nie zmienia konfiguracji: po `done` klient zapisuje nowy adres w `rs485.modules` (i `sensors[].module`).
  `409 busy` w trakcie podlewania, `409 rs485_busy` w trakcie wyszukiwania lub innej zmiany. `error`: `no_module` (nikt nie
  odpowiada), `unsupported` (to nie moduł `analog8`), `address_conflict` (nieczytelne odpowiedzi, zwykle dwa moduły pod tym
  adresem), `no_free_address`, `not_changed` (moduł został przy starym adresie), `module_lost` (nie odpowiada pod żadnym),
  `bus_changed`.
- `501 not_implemented`: obraz z `CONFIG_GC_MODBUS_ENABLE` (monitor przekaźników zajmuje port).

### Czujniki na modułach RS485 (od 0.6.0-rc.3, ADR-054; dowolna wielkość od 0.6.0-rc.5, ADR-057)

Konfiguracja `config.sensors[]`, najwyżej 16 (`hard_limits.max_sensors`; do 0.6.0-rc.4: 8). Od 0.6.0-rc.5 może ją zmieniać także
token API; moduły (`rs485`) nadal tylko sesja hasła. Gotowy przykład: [`examples/sensors.json`](examples/sensors.json).

| Pole | Domyślnie | Opis |
|---|---|---|
| `id` | wymagane | 1–999, stałe: wiąże czujnik z encją Home Assistant i historią. Nowemu czujnikowi nie nadawać numeru usuniętego |
| `name`, `enabled` | wymagane, `true` | nazwa do 32 B |
| `type` | wymagane | profil, tabela niżej |
| `module`, `channel` | wymagane | adres modułu z `rs485.modules` i wejście 1–8; na jednym wejściu jeden czujnik |
| `min_mbar`, `max_mbar`, `offset_mbar` | 0, wymagane, 0 | **tylko `pressure`**: ciśnienie przy 4 i 20 mA (−1000…100000, różnica co najmniej 100) i korekta (±1000), liczby całkowite |
| `value_4ma`, `value_20ma`, `offset` | wymagane, wymagane, 0 | **pozostałe typy**: wartości przy 4 i 20 mA oraz korekta w jednostce pomiaru, ±1 000 000, do 6 miejsc po przecinku |
| `unit` | z profilu | `generic_linear`: wymagana, do 16 B. Inne typy: można pominąć, inna niż w profilu daje `unit_mismatch` |
| `decimals` | z profilu | 0–4, tylko do wyświetlania; API podaje pełną wartość |
| `filter_s` | 0 | stała czasowa wygładzania 0–600 s, 0 = wyłączone |
| `max_age_s` | 15 | 2–3600; starsza próbka daje stan `stale` |
| `alarm_low`, `alarm_high` | brak | progi w jednostce pomiaru (ciśnienie w barach), wewnątrz skali; brak pola lub `null` = bez alarmu |
| `alarm_hysteresis` | 0 | wymagana przy alarmie: co najmniej 0,1 % skali, mniejsza niż odstęp progów |
| `zones` | `[]` | id sekcji, których czujnik dotyczy. Tylko opis, bez wpływu na podlewanie |

Pola o wartości domyślnej nie są odsyłane w `GET config`. Profile podaje `GET config` → `sensor_types:[{type,unit,decimals,
example_4ma,example_20ma}]`; przykładowa skala to propozycja dla formularza, nie ograniczenie.

| `type` | Jednostka | Przykład 4 / 20 mA | | `type` | Jednostka | Przykład 4 / 20 mA |
|---|---|---|---|---|---|---|
| `pressure` | bar | 0 / 16 | | `water_level` | m | 0 / 2 |
| `soil_moisture` | % VWC | 0 / 100 | | `solar_radiation` | W/m² | 0 / 1500 |
| `soil_temperature` | °C | −30 / 70 | | `valve_current` | A | 0 / 2 |
| `soil_suction` | kPa | 0 / 100 | | `conductivity` | mS/cm | 0 / 10 |
| `air_temperature` | °C | −40 / 60 | | `ph` | pH | 0 / 14 |
| `air_humidity` | % RH | 0 / 100 | | `generic_linear` | własna | 0 / 100 |
| `wind_speed` | m/s | 0 / 30 | | | | |

Wartość = v4 + (prąd − 4000 µA) × (v20 − v4) / 16000 + korekta. Tylko `generic_linear` może mieć skalę malejącą. Ciśnienie jest
zaokrąglane do 1 mbar i nigdy nie schodzi poniżej `min_mbar`. `valve_current` to prąd cewek w amperach zmierzony przetwornikiem;
prąd pętli 4–20 mA jest zawsze osobno, w `current_ua`.

**Zapis przez starszego klienta (`PUT config`).** Konfiguracja zawiera `"sensor_schema":2`; klient, który ją odsyła, zna wszystkie
pola i decyduje o wszystkim. Bez tego pola: brak `sensors` (i `rs485`) znaczy „bez zmian”, w czujnikach zostają pola, których klient
nie podał, a żądanie usuwające albo zmieniające typ czujnika innego niż `pressure` dostaje `422` z kodem `old_client`. Wszystkie
czujniki usuwa `"sensors":[]`.

Odczyty: pole `sensors` w `GET status` (tylko gdy są czujniki) i w `GET rs485`, tylko czujniki z `enabled:true`:
`[{id,name,type,state,mbar?,current_ua?,age_ms?,quality,value?,unit,decimals,alarm?}]`.
- `mbar` tylko dla ciśnienia przy `state:"ok"`, jak od rc.3. `value` to ta sama liczba w jednostce `unit`, dla każdego typu.
  Bez pomiaru nie ma ani `value`, ani `mbar`: nigdy zera i nigdy ostatniej wartości.
- `quality`: `good` (pomiar), `limit` (koniec zakresu, wartość graniczna), `none` (brak pomiaru). Klient, który nie zna stanu,
  może polegać na tym polu.
- `current_ua` i `age_ms` to ostatni znany prąd pętli i jego wiek. Zostają też po utracie modułu i nie są wygładzane.
- `alarm`: `none`, `low` albo `high`, tylko gdy czujnik ma próg.

| `state` | `quality` | Znaczenie |
|---|---|---|
| `ok` | `good` | pomiar, 3600–19999 µA |
| `waiting` | `none` | nie było jeszcze odczytu |
| `off` | `none` | magistrala albo odczyt modułu wyłączony |
| `offline` | `none` | moduł nie odpowiada albo błąd portu |
| `wrong_range` | `none` | wejście modułu ustawione na napięcie lub surowy kod |
| `open` | `none` | prąd poniżej 3600 µA: przerwany lub zamieniony przewód, brak zasilania czujnika |
| `over` | `limit` | tylko ciśnienie: 20 mA, koniec zakresu, bez wartości; prawdziwe ciśnienie może być wyższe |
| `saturated` | `limit` | pozostałe typy: 20 mA, `value` to koniec skali, prawdziwa wartość może być dalej. Moduł nie pokazuje więcej niż 20 mA, więc zwarcie wygląda tak samo |
| `stale` | `none` | moduł uchodzi za działający, ale próbka jest starsza niż `max_age_s` |
| `range_floor` | `none` | wejście modułu ustawione na 4–20 mA i pokazuje 4 mA: początek skali albo przerwany przewód, nie da się odróżnić. Ciśnienie pokazuje wtedy `ok` |

**3600–3999 µA** to nadal pomiar: zdrowy przetwornik może spoczywać tuż poniżej 4 mA. Ciśnienie pokazuje wtedy `min_mbar`, pozostałe
typy liczą wprost poza początek skali (np. 3600 µA przy 0–100 % daje −2,5 %), żeby odchyłka była widoczna; usuwa ją `offset`.

**Wygładzanie i alarmy** liczą się raz na nową próbkę (ok. 1 s), bez udziału przeglądarki i zapytań. Wygładzanie zaczyna od nowa po
każdej przerwie w pomiarze oraz po zmianie skali, jednostki lub wejścia. Alarm to ostrzeżenie `sensor_low` albo `sensor_high` z `detail`
`#<id> <nazwa>` w `GET alarms` i w historii. Kończy się, gdy wartość wróci za próg o histerezę, albo po wyłączeniu odczytu, usunięciu
czujnika lub progu. Utrata modułu ani przerwany przewód go nie kończą. Alarm niczego nie blokuje i nie zatrzymuje podlewania.

Kody walidacji: `equal_ends` (równe końce skali), `descending` (skala malejąca poza `generic_linear`), `unit_mismatch`, `outside_scale`
(próg poza skalą), `below_low` (próg górny nie wyższy niż dolny), `old_client`, poza tym ogólne (`duplicate`, `unknown_ref`, `range`…).

Sterownik publikuje odczyty w MQTT od 0.6.0-rc.5 ([MQTT.md](MQTT.md)), ale ich nie przechowuje. Historię zapisuje GardenControl Server
([SERVER.md](SERVER.md), „Czujniki”).

### Przepływomierz (od 0.7.0, ADR-063)

Konfiguracja `config.flow` (sekcja chroniona: tylko sesja hasła), działa bez restartu:

| Pole | Domyślnie | Znaczenie |
|---|---|---|
| `enabled` | `false` | liczenie impulsów |
| `input` | 0 | wejście DI (1…N). Musi mieć `function` równe `none`, także gdy jest wyłączone: inaczej `input_in_use`; nieistniejące: `unknown_ref` |
| `pulses_per_litre` | 480 | 1–100000, trzy miejsca po przecinku |
| `offset_hz` | −4 | −100…100 |

Wzór: `F [Hz] = pulses_per_litre / 60 · Q [l/min] + offset_hz`. Wartości domyślne to wzór producenta YF-B10, `F = 8·Q − 4`, z błędem
do 5 %. Klient, który pominie sekcję `flow` w `PUT config`, jej nie zmienia.

Wybrane wejście przestaje działać jak przełącznik: nie zapisuje zmian w historii, a w `status.inputs[]` ma `"function":"flow"`.

`GET status` → `flow` (tylko gdy `enabled`): `{input,state,hz?,lpm?,total_l,total_since_utc,measurement{pulses,flow_s,elapsed_s,litres}}`

| `state` | `hz`, `lpm` | Znaczenie |
|---|---|---|
| `starting` | brak | trwa pierwsze 2 s pomiaru |
| `flowing` | średnia z ostatnich 2 s | są impulsy |
| `no_pulses` | 0 | woda stoi **albo** czujnik jest odłączony; tego nie da się odróżnić |
| `error` | brak | licznik impulsów nie działa, kolejna próba co 10 s |

- `total_l` zapisuje się w pamięci nieulotnej najwyżej raz na minutę: po restarcie może brakować ostatniej minuty. Zmiana kalibracji
  nie przelicza wody już zsumowanej.
- `measurement` liczy od `POST flow/measure`, zmiany wejścia albo restartu. Nowa kalibracja po przepuszczeniu znanej ilości wody:
  `pulses_per_litre = (pulses − offset_hz · flow_s) / litry`.
- Pomiar tylko informuje. Alarmów (brak wody, wyciek, przepływ przy zamkniętych zaworach) i litrów na sekcję jeszcze nie ma.

### Sieć: Ethernet i Wi-Fi (od 0.4.0, ADR-033)

Konfiguracja `config.network` (sekcja chroniona: tylko sesja hasła): dotychczasowe `hostname`, `dhcp`, `ip`, `netmask`,
`gateway`, `dns` (dotyczą Ethernetu) oraz `mode` = `ethernet` (domyślnie, także dla starszych konfiguracji), `wifi`
albo `both` (oba łącza, Ethernet ma pierwszeństwo dla trasy domyślnej) i `wifi_ssid` (≤ 32 bajty, wymagane dla `wifi`
i `both`, bez znaków sterujących). Wi-Fi: tylko WPA2/WPA3 (sieci otwarte i WEP/WPA odrzucane), adres zawsze z DHCP,
ponowne łączenie z odstępem od 1 s do 60 s, kraj `CONFIG_GC_WIFI_COUNTRY` (domyślnie `PL`). Zmiany działają po restarcie.
`GET diagnostics` → `network.mode` i `network.wifi{started,connected,has_ip,ip,ssid,rssi_dbm,channel,reconnects,
last_reason}`, `memory.psram{size,free}`, `memory.internal_free`, `memory.internal_min_free`. Symulator nie ma radia:
zapisuje konfigurację i hasło, w diagnostyce `wifi{simulated:true}`.

### Historia

- `GET history?since=<seq>&limit=1-100` — zdarzenia o `seq > since`, od najstarszego (odpytywanie przyrostowe).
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
| `POST service/test`, `POST service/test/stop` | `{"request_id":"…","duration_s":N?}`, `{}` | od 0.5.0: szybki test sekcji w trybie serwisowym, patrz „Szybki test sekcji” |
| `POST usage/reset` | `{"target":"…"}` | od 0.5.0: zerowanie liczników, tylko sesja hasła, patrz „Liczniki eksploatacyjne” |
| `POST rs485/scan` | `{"first":1,"last":247}` | od 0.6.0: wyszukiwanie urządzeń na RS485 w tle, patrz „RS485” |
| `POST rs485/assign` | `{"address":N}` | od 0.6.0-rc.4: nadanie modułowi wolnego adresu, tylko sesja hasła, patrz „RS485” |
| `POST flow/measure` | `{}` | od 0.7.0: pomiar do kalibracji zaczyna się od zera; `409 flow_disabled`, gdy przepływomierz jest wyłączony |
| `POST flow/reset` | `{}` | od 0.7.0: zerowanie łącznej ilości wody, tylko sesja hasła (`403 session_required` dla tokenu) |
| `POST auth/password` | `{"current":"…","new":"…"}` | unieważnia wszystkie sesje |
| `PUT config` | `{"expected_revision":N,"config":{…}}` | walidacja atomowa; `409 revision_conflict`; `409 busy` w trakcie podlewania; zapis A/B z CRC |
| `POST config/reset` | `{"confirm":"RESET","expected_revision":N}` | przywraca bezpieczną konfigurację domyślną (nie usuwa hasła administratora) |
| `POST secrets/mqtt` | `{"password":"…"}` | hasło MQTT tylko do zapisu (pusty ciąg usuwa) |
| `POST secrets/wifi` | `{"password":"…"}` | od 0.4.0: hasło Wi-Fi tylko do zapisu, tylko sesja hasła (`403 session_required` dla tokenu); 8–63 znaki albo 64 cyfry szesnastkowe, pusty ciąg usuwa; działa po restarcie |
| `POST ota` | obraz `.bin` (`application/octet-stream`) | od 0.4.0: aktualizacja firmware, patrz „Aktualizacja firmware” |
| `POST bench/i2c_fault` | `{"duration_ms": 100–60000}` | **tylko obraz testowy** (`CONFIG_GC_BENCH_FAULT_INJECT`, ADR-036; `hw_status` `BENCH_TEST`, `caps` `bench_i2c_fault`): ekspander przekaźników przestaje odpowiadać na podany czas, potem wraca. Tylko sesja hasła (`403 session_required`), `409 fault_active` w trakcie. W obrazach wydania `404` |
| `POST signals/test` | `{}` | od 0.3.0: test diody stanu (czerwona, zielona, niebieska, biała po 0,6 s) i jeden dźwięk 200 ms — także gdy są wyłączone w konfiguracji lub trwa cisza nocna; `501 not_implemented` bez sprzętowej obsługi |
| `POST display/next`, `POST display/test` | `{}` | od 0.6.0: następny ekran (budzi wygaszony wyświetlacz), obraz testowy przez 10 s; `409 display_disabled` przy wyłączonym wyświetlaczu |

Odpowiedź polecenia: `{"ok":true,…}` lub błąd z tabeli powyżej.

### Aktualizacja firmware (od 0.4.0, ADR-032, ADR-034)
![Rozbrojenie, wysłanie pliku, kontrola, restart i próba zakończona zatwierdzeniem albo powrotem](images/how/update.svg)

`POST /api/v1/ota`, treść: plik obrazu sterownika (`controller/gardencontrol-controller-<wersja>.bin` z wydania),
`Content-Type: application/octet-stream`, opcjonalnie nagłówek `X-Image-SHA256: <64 hex>` (wartość z `SHA256SUMS`).

- **Kto:** sesja hasła z panelu lokalnego albo token API utworzony z `"firmware":true` (GardenControl Server, ADR-034).
  Uprawnienie nadaje się tylko przy tworzeniu tokenu w sesji hasła i nie da się go dodać później; token bez niego →
  `403 session_required`. Zdarzenie `ota_started` ma `detail` `session` albo `api_token`. `GET info` → `caps` zawiera
  `ota_v1`, gdy urządzenie obsługuje aktualizację.
- **Kiedy:** sterownik rozbrojony (`409 must_disarm`), bez pracującej ani oczekującej sekcji (`409 busy`), wszystkie wyjścia
  potwierdzone jako wyłączone (`409 outputs_not_off`). Sprawdza to silnik i zakłada blokadę konserwacji (`maintenance` w
  `GET status`): do restartu albo błędu uzbrojenie i zmiana konfiguracji zwracają `409 maintenance`. STOP działa zawsze.
  Pozostawiona blokada wygasa po 10 min.
- **Kontrola obrazu:**
  - znacznik typu obrazu w treści: obraz commissioning → `422 ota_wrong_image`; obraz bez znacznika (także sterowniki
    sprzed 0.4.0) → `422 ota_not_gardencontrol`;
  - SHA-256 całego pliku, jeśli podano nagłówek → `422 ota_sha256_mismatch`;
  - na urządzeniu: format, układ, suma kontrolna i SHA-256 dołączone przez ESP-IDF, nazwa projektu → `422 ota_image_invalid`;
  - rozmiar ≤ partycja OTA (3 MB) → `413`.
  - Podpisu obrazu nie ma (decyzja właściciela 2026-12-13): każdy, kto zna hasło panelu albo ma token z uprawnieniem
    `firmware`, może wgrać dowolny obraz z tym znacznikiem.
- **Wynik:** `{"ok":true,"version":"…","bytes":N,"restarting":true}`. Restart po 2 s. Nowa wersja startuje **na próbę**: po
  `CONFIG_GC_OTA_CONFIRM_AFTER_S` (60 s) poprawnej pracy (przekaźniki zainicjowane i w znanym stanie, NVS, konfiguracja, serwer
  WWW, silnik) zatwierdza się sama (zdarzenie `ota_confirmed`). Podlewanie w tym czasie nie przeszkadza (od 0.6.0-rc.6). Jeśli przed `CONFIG_GC_OTA_CONFIRM_DEADLINE_S` (180 s) nie
  jest zdrowa albo zrestartuje się wcześniej, bootloader wraca do poprzedniej wersji (`ota_rollback`).
- **W trakcie** (kilka sekund na 1 MB) jedyny wątek serwera WWW jest zajęty: panel i REST nie odpowiadają. STOP z wejścia
  DI i z MQTT działa.
- **0.5.0-rc.3 i rc.4:** przy połączonym MQTT sterownik resetuje się (`task_wdt`) po około 5 s wysyłania i wraca do
  działającej wersji, rozbrojony; serwer pokazuje wtedy `device_unreachable`. Na czas aktualizacji z tych wersji wyłącz
  MQTT (ADR-046, poprawione od 0.5.0-rc.5).
- Zdarzenia (`type: info`): `maintenance_on`, `ota_started`, `ota_failed` (`detail`: kod), `ota_applied` (`detail`: wersja),
  `maintenance_off`, po restarcie `ota_confirmed` / `ota_rollback`.
- `GET diagnostics` → `ota{image, running_partition, running_version, pending_verify, next_partition, max_image_bytes,
  last_rejected_version}`; w symulatorze `ota{simulated, uploads_accepted}`: symulator sprawdza obraz tak samo, ale niczego
  nie wgrywa i nie restartuje się.

## Symulator (`/api/v1/sim/*`)

Dostępne wyłącznie w symulatorze (w firmware `404`), wymagają tokenu:

- `POST sim/input {"channel":1-16,"active":bool}` — stan wejścia cyfrowego.
- `POST sim/fault {"fault":"write"|"read"|"stick"|"register"|"inputs"|"clear","channel":N}` — wstrzykiwanie awarii sterownika wyjść/wejść. Przy `--modbus` dla kanałów > 8 awaria dotyczy całego modułu: `write` = moduł nie odpowiada (timeouty), `read` = błędy CRC, `stick`/`register` = moduł potwierdza zapis bez przełączenia.
- `POST sim/time {"advance_s":N,"valid":bool}` — przesunięcie czasu / unieważnienie zegara.
- `POST sim/rs485 {"online":bool,"channel":1-8,"value":0-65535,"range":0-4}` — symulowany moduł analogowy (adres 1): odcięcie przewodu (`online:false`; pominięte = `true`), prąd wejścia w µA i jego zakres. Przerwany przewód czujnika: `value` 0, nasycenie: 20000. Opcja `--sensors-demo` symulatora daje przy pierwszym starcie cztery czujniki z zawsze takimi samymi odczytami: 4 bar, 50 % VWC, 1 A i 77 we własnej skali. Pod adresem 5 symulator ma urządzenie nieobsługiwane przez firmware.
- `POST sim/flow {"hz":0-1000,"fault":bool}` — symulowany czujnik przepływu: stała częstotliwość impulsów, awaria licznika.
- `POST sim/reboot {}` — symulowany restart (rdzeń startuje ponownie, zawsze rozbrojony).

## Przykład (symulator)

```bash
B=http://127.0.0.1:18080/api/v1
J='Content-Type: application/json'
TOK=$(curl -s -X POST -H "$J" $B/auth/login -d '{"password":"…"}' | python3 -c 'import sys,json;print(json.load(sys.stdin)["token"])')
curl -s -X POST -H "$J" -H "Authorization: Bearer $TOK" $B/arm -d '{"mode":"manual"}'
curl -s -X POST -H "$J" -H "Authorization: Bearer $TOK" $B/zones/1/start -d '{"request_id":"r-001","duration_s":60}'
curl -s -X POST -H "$J" -H "Authorization: Bearer $TOK" $B/stop -d '{}'
```
