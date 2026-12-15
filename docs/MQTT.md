# MQTT i Home Assistant

MQTT jest opcjonalny i domyślnie **wyłączony**. Sterownik działa w pełni lokalnie bez brokera i bez HA. Logika jest wspólna dla firmware (esp-mqtt) i symulatora (własny klient MQTT 3.1.1): `components/gc_core/src/mqtt_bridge.cpp`. Każde polecenie trafia do tej samej kolejki silnika co polecenia z WWW.

## Konfiguracja (`config.mqtt`)

| Pole | Domyślnie | Uwagi |
|---|---|---|
| `enabled` | `false` | |
| `host`, `port` | `""`, `1883` | symulator łączy się wyłącznie z brokerem, którego **rozwiązany** adres należy do 127.0.0.0/8 (inaczej stan `refused_non_loopback_broker` lub błąd połączenia) |
| `username` | `""` | hasło ustawiane osobno: `POST /api/v1/secrets/mqtt` (tylko zapis, NVS) |
| `client_id` | id urządzenia | |
| `base_topic` | `gardencontrol` | symulator: `gardencontrol-sim` (oddzielny namespace) |
| `discovery`, `discovery_prefix` | `true`, `homeassistant` | |
| `allow_arm` | `false` | uzbrajanie przez MQTT wyłączone; rozbrajanie i STOP zawsze dozwolone |

TLS nie jest zaimplementowany (P1). Broker powinien mieć osobne konto i ACL ograniczone do `<base_topic>/<device_id>/#` oraz `homeassistant/#`.

## Tematy

Baza: `B = <base_topic>/<device_id>` (np. `gardencontrol/gc-a1b2c3`).

| Temat | Kierunek | Retain | Treść |
|---|---|---|---|
| `B/availability` | publ. | tak | `online` po połączeniu i subskrypcji; LWT `offline` (QoS1, retain) |
| `B/state` | publ. | tak | JSON: `mode`, `phase`, `armed`, `zone_id`, `zone_name`, `program_id`, `remaining_s`, `alarm`, `alarms`, `rain`, `next_run`, `uptime_s`, `time_valid`, `simulated`, `revision` (od 0.3.0) — co 1 s w trakcie pracy, co 60 s w spoczynku, natychmiast po zmianie |
| `B/zone/<id>/state` | publ. | tak | `{"active":bool,"output_state":"off"\|"on"\|"unknown","remaining_s":N,"manual_duration_s":N}` — po zmianie i (od 0.5.0) co 5 min bez zmiany |
| `B/program/<id>/state` | publ. | tak | `{"running":bool,"next_run":…}` — po zmianie i (od 0.5.0) co 5 min bez zmiany |
| `B/cmd_result` | publ. | nie | `{"command":"zone/1/start","result":"ok"\|kod błędu,"request_id":…}`; od 0.3.0 także `proto`, `boot_id`, `ts` i `request_id` dla STOP |
| `B/meta` | publ. | tak | od 0.3.0: wersja protokołu serwer↔sterownik, `boot_id`, `config_revision`, `history_last_seq`, `caps` — `docs/PROTOCOL.md` |
| `B/event` | publ. | nie | od 0.3.0: strumień zdarzeń historii (jak `GET history`) z `boot_id`; maks. 8 na cykl publikacji |
| `B/cmd/#` | subskr. | — | polecenia (niżej) |
| `homeassistant/status` | subskr. | — | `online` od HA → ponowna publikacja discovery i stanu |

Utrata wiadomości (od 0.5.0, ADR-044): gdy esp-mqtt usunie z kolejki wiadomość, której nie zdążył wysłać (starszą
niż 30 s), sterownik najwyżej raz na 10 s wysyła ponownie `B/state`, `B/meta` i stany wszystkich sekcji i programów.
Diagnostyka: `mqtt.outbox_deleted` (usunięte przez esp-mqtt) i `mqtt.publish_lost` (zgłoszenia do mostka). Utracone
zdarzenia `B/event` serwer i tak uzupełnia przez REST (`history?since=`).

## Polecenia (`B/cmd/...`)

| Temat | Payload | Działanie |
|---|---|---|
| `stop` | dowolny | STOP ALL + rozbrojenie. Zawsze wykonywany (także w oknie po połączeniu i jako duplikat) |
| `mode` | `disarmed` lub (od 0.3.0) JSON `{"mode":"disarmed","request_id":…}` | rozbrojenie (zawsze dozwolone) |
| `mode` | `auto`/`manual`/`service` | tylko gdy `allow_arm=true`, inaczej `not_allowed` |
| `alarms/ack_all` | dowolny | potwierdzenie alarmów (nie uzbraja) |
| `zone/<id>/start` | `PRESS`, liczba sekund lub JSON | start ręczny (wymaga trybu manual/service) |
| `zone/<id>/stop` | dowolny | |
| `zone/<id>/duration` | liczba lub `{"duration_s":N}` | czas ręczny (encja `number`) |
| `program/<id>/start`, `program/<id>/stop` | dowolny / JSON | |

Opcjonalny JSON: `{"request_id":"…","duration_s":N,"ts":<unix UTC>}`. Powtórzony `request_id` dla tego samego polecenia i obiektu zwraca `duplicate` bez nowej akcji (klucz: źródło + typ + id + `request_id`; polecenia zatrzymujące i rozbrojenie nigdy nie są deduplikowane).

Payload bez JSON jest akceptowany ściśle (od v0.2.0): liczba sekund — wyłącznie cyfry, maks. 6 znaków, 1 … twardy limit sekcji; inny tekst — drukowalne ASCII, maks. 16 znaków (np. `PRESS`); wszystko inne → `bad_payload`.

Wynik `timeout` oznacza, że silnik nie podjął polecenia w 3 s — polecenie jest anulowane i nie wykona się później. Wynik `cancelled_by_stop`: polecenie czekało w kolejce, gdy przyszedł STOP.

### Odrzucane polecenia (bezpieczeństwo)

| Warunek | `result` |
|---|---|
| wiadomość z flagą **retain** (np. pozostawiona na brokerze) | brak odpowiedzi; licznik `rejected_retained` |
| pusty payload (czyszczenie retained) | brak odpowiedzi; licznik `rejected_invalid` |
| start/zmiana trybu w ciągu 3 s od (re)subskrypcji | `rejected_reconnect_window` |
| start z flagą **DUP** (retransmisja QoS1) | `rejected_duplicate` |
| `ts` różni się od czasu urządzenia o > 30 s lub czas urządzenia nieważny | `stale` |
| payload > 256 B, niepoprawny JSON/liczba | `bad_json`/`bad_payload`/`invalid_duration` |
| nieznany temat, np. `relay/1/on` | `unknown_command` |
| więcej niż 5 poleceń/s (pula 10) — poza STOP | brak odpowiedzi; licznik `rejected_rate` (ochrona dziennika zdarzeń i flash przed zalewem) |

Nie ma żadnego polecenia sterującego bezpośrednio przekaźnikiem.

## Home Assistant Discovery

Publikowane (retained, QoS1) pod `homeassistant/<component>/<device_id>/<object>/config`, partiami po 8 na cykl (ograniczenie bufora na urządzeniu). Jedno urządzenie HA na sterownik; nazwy encji po polsku lub angielsku (`config.language`).

- `sensor`: tryb, faza, aktywna sekcja, pozostały czas, liczba alarmów, następny start, uptime; per sekcja: pozostały czas; per program: następny start.
- `binary_sensor`: problem (alarm), deszcz (gdy skonfigurowano wejście `rain`); per sekcja/program: praca. Gdy stan wyjścia sekcji jest nieznany (`output_state = unknown`), encja „praca” sekcji ma stan `unknown` w HA — nigdy `off` (SAFETY.md).
- `button`: STOP ALL, rozbrój, potwierdź alarmy; per sekcja: start, stop; per program: start, stop.
- `number`: czas ręczny sekcji (1 s … `max_s`).
- `select`: tryb — **tylko** gdy `allow_arm=true`.
- Brak encji `switch` dla przekaźników (ADR-010).

Po zmianie konfiguracji encje usuniętych sekcji/programów są czyszczone (pusty retained payload).

## Testowy broker (izolowany)

Do testów służy wyłącznie lokalny broker amqtt 0.12.2 (ADR-015):

```bash
scripts/mqtt-test-broker.sh          # 127.0.0.1:18883, anonimowy, bez $SYS, bez websocketów
.venv-mqtt/bin/python -I tests/integration/test_mqtt_sim.py --sim build-host/simulator/gc_simulator
```

Test integracyjny uruchamia własny broker (127.0.0.1:18893) i symulator (127.0.0.1:18091) i sprawdza: availability, discovery bez `switch`, stan, odrzucenie retained startu odtworzonego po połączeniu, pusty payload, przeterminowany `ts`, start przez MQTT, odmowę uzbrojenia, STOP, odrzucenie surowego polecenia przekaźnika i LWT `offline` po zabiciu procesu symulatora.
