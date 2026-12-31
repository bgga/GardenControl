# MQTT i Home Assistant

MQTT jest opcjonalny i domyślnie **wyłączony**. Sterownik działa w pełni lokalnie bez brokera i bez HA. Logika jest wspólna dla firmware (esp-mqtt) i symulatora (własny klient MQTT 3.1.1): `components/gc_core/src/mqtt_bridge.cpp`. Każde polecenie trafia do tej samej kolejki silnika co polecenia z WWW.

![Sterownik publikuje stan do brokera i odbiera z niego polecenia](images/how/mqtt.svg)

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
| `B/sensor/<id>/state` | publ. | tak | od 0.6.0-rc.5 (ADR-057): `{"type","state","quality":"good"\|"limit"\|"none","value":liczba\|null,"unit","current_ua":N\|null,"alarm":"none"\|"low"\|"high"}`. Zmiana stanu lub alarmu od razu, zmiana wartości najwyżej co 10 s, bez zmian co 5 min. Bez pomiaru `value` to `null`, nigdy zero ani ostatnia wartość. Stany: [API.md](API.md), „Czujniki na modułach RS485”. Usunięcie czujnika czyści temat |
| `B/flow/state` | publ. | tak | od 0.7.0 (ADR-063), tylko gdy przepływomierz jest włączony: `{"state":"starting"\|"flowing"\|"no_pulses"\|"error","lpm":liczba\|null,"hz":liczba\|null,"total_l":liczba}`. Zmiana stanu od razu, zmiana wartości najwyżej co 10 s, bez zmian co 5 min |
| `B/cmd_result` | publ. | nie | `{"command":"zone/1/start","result":"ok"\|kod błędu,"request_id":…}`; od 0.3.0 także `proto`, `boot_id`, `ts` i `request_id` dla STOP |
| `B/meta` | publ. | tak | od 0.3.0: wersja protokołu serwer↔sterownik, `boot_id`, `config_revision`, `history_last_seq`, `caps` — `docs/PROTOCOL.md` |
| `B/event` | publ. | nie | od 0.3.0: strumień zdarzeń historii (jak `GET history`) z `boot_id`; maks. 8 na cykl publikacji |
| `B/cmd/#` | subskr. | — | polecenia (niżej) |
| `homeassistant/status` | subskr. | — | `online` od HA → ponowna publikacja discovery i stanu |
| `homeassistant/sensor/<device_id>_sensor/+/config` | subskr. | — | od 0.6.0-rc.5: własne encje czujników pozostawione na brokerze; nieznane są kasowane |
| `homeassistant/binary_sensor/<device_id>/+/config`, `homeassistant/select/<device_id>/+/config` | subskr. | — | od 0.6.0-rc.7: to samo dla sekcji, programów, wejścia deszczu i wyboru trybu |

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
| `zone/<id>/start` | `PRESS`, liczba sekund lub JSON | start ręczny (wymaga uzbrojonego sterownika: auto, manual albo service) |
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

Po zmianie konfiguracji encje usuniętych sekcji/programów są czyszczone (pusty retained payload), a od 0.6.0-rc.7 także ich tematy
stanu. Jeśli usunięto je bez połączenia z brokerem, sterownik zrobi to przy następnym połączeniu, także po restarcie.

### Czujniki (od 0.6.0-rc.5, ADR-057)
Każdy skonfigurowany czujnik 4–20 mA ma encję `sensor` na tym samym urządzeniu, pod
`homeassistant/sensor/<device_id>_sensor/<id>/config`, z `unique_id` `<device_id>_sensor<id>`.

- **Zmiana nazwy** zmienia tylko nazwę: encja, jej identyfikator i historia w HA zostają.
- **Dostępność** jest osobna dla pomiaru: encja jest niedostępna, gdy sterownik jest offline albo `value` to `null` (przerwany
  przewód, brak modułu, stary odczyt, wyłączony odczyt, ciśnienie przy 20 mA). Przy `quality` `limit` pokazuje wartość graniczną.
  Atrybuty encji podają `state`, `quality` i `alarm`.
- **Wyłączenie** czujnika robi encję niedostępną, **usunięcie** kasuje ją razem z tematem stanu. Gdy czujnik usunięto bez
  połączenia z brokerem, sterownik skasuje encję przy następnym połączeniu, także po restarcie.

| Typ | `device_class` | Jednostka w HA | | Typ | `device_class` | Jednostka w HA |
|---|---|---|---|---|---|---|
| `pressure` | `pressure` | bar | | `water_level` | `distance` | m |
| `soil_moisture` | `moisture` | % | | `solar_radiation` | `irradiance` | W/m² |
| `soil_temperature`, `air_temperature` | `temperature` | °C | | `valve_current` | `current` | A |
| `soil_suction` | `pressure` | kPa | | `conductivity` | `conductivity` | mS/cm |
| `air_humidity` | `humidity` | % | | `ph` | `ph` | brak (wymóg HA) |
| `wind_speed` | `wind_speed` | m/s | | `generic_linear` | brak | z konfiguracji |

**Przepływomierz (od 0.7.0, ADR-063)** ma dwie encje pod `homeassistant/sensor/<device_id>_sensor/`: `flow_rate` (`volume_flow_rate`,
L/min, niedostępna bez pomiaru) i `flow_total` (`water`, L, `total_increasing`). Wyłączenie przepływomierza kasuje obie encje i temat
stanu, także po restarcie. Zero bez impulsów nie dowodzi, że woda stoi: tak samo wygląda odłączony czujnik (`state` `no_pulses`).

Klasy z tabeli sprawdzone w kodzie Home Assistant (2026-12-19). `conductivity` jest w HA od niedawna: starsza instalacja może odrzucić taką
encję. Alarmy czujników są też w `B/state` (`alarm`, `alarms`) i w `B/event`.

## Testowy broker (izolowany)

Do testów służy wyłącznie lokalny broker amqtt 0.12.2 (ADR-015):

```bash
scripts/mqtt-test-broker.sh          # 127.0.0.1:18883, anonimowy, bez $SYS, bez websocketów
.venv-mqtt/bin/python -I tests/integration/test_mqtt_sim.py --sim build-host/simulator/gc_simulator
```

Test integracyjny uruchamia własny broker (127.0.0.1:18893) i symulator (127.0.0.1:18091) i sprawdza: availability, discovery bez `switch`, stan, odrzucenie retained startu odtworzonego po połączeniu, pusty payload, przeterminowany `ts`, start przez MQTT, odmowę uzbrojenia, STOP, odrzucenie surowego polecenia przekaźnika i LWT `offline` po zabiciu procesu symulatora.
