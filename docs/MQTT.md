# MQTT i Home Assistant

MQTT jest opcjonalny i domyślnie **wyłączony**. Sterownik działa w pełni lokalnie bez brokera i bez HA. Logika jest wspólna dla firmware (esp-mqtt) i symulatora (własny klient MQTT 3.1.1): `components/gc_core/src/mqtt_bridge.cpp`. Każde polecenie trafia do tej samej kolejki silnika co polecenia z WWW.

## Konfiguracja (`config.mqtt`)

| Pole | Domyślnie | Uwagi |
|---|---|---|
| `enabled` | `false` | |
| `host`, `port` | `""`, `1883` | symulator łączy się wyłącznie z adresami loopback (inaczej stan `refused_non_loopback_broker`) |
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
| `B/state` | publ. | tak | JSON: `mode`, `phase`, `armed`, `zone_id`, `zone_name`, `program_id`, `remaining_s`, `alarm`, `alarms`, `rain`, `next_run`, `uptime_s`, `time_valid`, `simulated` — co 1 s w trakcie pracy, co 60 s w spoczynku, natychmiast po zmianie |
| `B/zone/<id>/state` | publ. | tak | `{"active":bool,"remaining_s":N,…}` |
| `B/program/<id>/state` | publ. | tak | `{"running":bool,"next_run":…}` |
| `B/cmd_result` | publ. | nie | `{"command":"zone/1/start","result":"ok"\|kod błędu,"request_id":…}` |
| `B/cmd/#` | subskr. | — | polecenia (niżej) |
| `homeassistant/status` | subskr. | — | `online` od HA → ponowna publikacja discovery i stanu |

## Polecenia (`B/cmd/...`)

| Temat | Payload | Działanie |
|---|---|---|
| `stop` | dowolny | STOP ALL + rozbrojenie. Zawsze wykonywany (także w oknie po połączeniu i jako duplikat) |
| `mode` | `disarmed` | rozbrojenie (zawsze dozwolone) |
| `mode` | `auto`/`manual`/`service` | tylko gdy `allow_arm=true`, inaczej `not_allowed` |
| `alarms/ack_all` | dowolny | potwierdzenie alarmów (nie uzbraja) |
| `zone/<id>/start` | `PRESS`, liczba sekund lub JSON | start ręczny (wymaga trybu manual/service) |
| `zone/<id>/stop` | dowolny | |
| `zone/<id>/duration` | liczba lub `{"duration_s":N}` | czas ręczny (encja `number`) |
| `program/<id>/start`, `program/<id>/stop` | dowolny / JSON | |

Opcjonalny JSON: `{"request_id":"…","duration_s":N,"ts":<unix UTC>}`. Powtórzony `request_id` zwraca `duplicate` bez nowej akcji.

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

Nie ma żadnego polecenia sterującego bezpośrednio przekaźnikiem.

## Home Assistant Discovery

Publikowane (retained, QoS1) pod `homeassistant/<component>/<device_id>/<object>/config`, partiami po 8 na cykl (ograniczenie bufora na urządzeniu). Jedno urządzenie HA na sterownik; nazwy encji po polsku lub angielsku (`config.language`).

- `sensor`: tryb, faza, aktywna sekcja, pozostały czas, liczba alarmów, następny start, uptime; per sekcja: pozostały czas; per program: następny start.
- `binary_sensor`: problem (alarm), deszcz (gdy skonfigurowano wejście `rain`); per sekcja/program: praca.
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
