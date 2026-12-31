# Schematy protokołu serwer ↔ sterownik (`proto` 1)

Schematy JSON (draft 2020-12) dla wiadomości opisanych w `docs/PROTOCOL.md`. Wszystkie dopuszczają dodatkowe pola (protokół jest addytywny w obrębie `proto` 1). Używane przez testy integracyjne serwera (walidacja rzeczywistych wiadomości symulatora) i przez parser w `server/backend/gcserver/protocol.py`.

| Plik | Temat / endpoint |
|---|---|
| `meta.schema.json` | `B/meta` (retained) |
| `state.schema.json` | `B/state` (retained) |
| `zone_state.schema.json` | `B/zone/<id>/state` (retained) |
| `sensor_state.schema.json` | `B/sensor/<id>/state` (retained, firmware od 0.6.0-rc.5, ADR-057; dla Home Assistant, serwer czyta REST) |
| `flow_state.schema.json` | `B/flow/state` (retained, firmware od 0.7.0-rc.1, ADR-063; dla Home Assistant, serwer jeszcze nie czyta) |
| `event.schema.json` | `B/event`, elementy `GET /api/v1/history` |
| `cmd_result.schema.json` | `B/cmd_result` |
| `command.schema.json` | payload `B/cmd/<polecenie>` wysyłany przez serwer |
