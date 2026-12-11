# GardenControl

Lokalny, autonomiczny sterownik nawadniania dla **Waveshare ESP32-S3-ETH-8DI-8RO** (bez PoE): własny firmware ESP-IDF, panel WWW, REST API, MQTT/Home Assistant, symulator na serwerze.

Architektura hybrydowa (od 2026-12-11): sterownik działa samodzielnie; opcjonalny **GardenControl Server** (Docker, FastAPI + React PWA) zarządza wieloma sterownikami — `docs/HYBRID_ARCHITECTURE.md`, `docs/SERVER.md`.

> **Status 0.2.0: UNVERIFIED_HARDWARE / READY_FOR_BENCH_TESTS.** Wydanie po audycie v0.1.0 (`AUDIT_REPORT.md`). Obrazy zbudowane, testy hosta i symulacje awarii zaliczone, **brak testów na płytce**. Nie podłączaj elektrozaworów przed przejściem checklisty docs/HARDWARE_VALIDATION.md.

## Szybki start (serwer bez płytki)

```bash
scripts/setup-toolchain.sh                 # ESP-IDF v5.5.6 lokalnie w .toolchain/ (jednorazowo)
scripts/setup-dev.sh                       # venvy i narzędzia z plików blokad (cmake, ninja, broker testowy, serwer, UI, lint)
scripts/test.sh                            # testy hosta (+sanitizery, MQTT E2E, serwer, UI)
scripts/build.sh                           # oba obrazy ESP32-S3 + dist/<wersja>/ (bez flashowania)
scripts/run-simulator.sh                   # SYMULATOR: http://127.0.0.1:18080/ (kod setup na stdout)
scripts/run-server.sh                      # GardenControl Server (0.3.0-dev) bez Dockera: http://127.0.0.1:18088/
docker compose up -d --build               # serwer w Dockerze (docs/SERVER.md)
```

CI/CD: GitHub Actions — testy, analiza, skany, wydania (zawsze pre-release do czasu HIL), obraz w GHCR, instalator ESP Web Tools — [docs/CI_CD.md](docs/CI_CD.md). Lokalnie te same kroki: `scripts/setup-dev.sh`, `scripts/test.sh`, `scripts/lint.sh`.

Dokumentacja: [STATUS](docs/STATUS.md) · [CI/CD](docs/CI_CD.md) · [Architektura hybrydowa](docs/HYBRID_ARCHITECTURE.md) · [Protokół](docs/PROTOCOL.md) · [Serwer](docs/SERVER.md) · [API](docs/API.md) · [MQTT](docs/MQTT.md) · [Decyzje](docs/DECISIONS.md) · [Walidacja sprzętu](docs/HARDWARE_VALIDATION.md) · [Wydanie](RELEASE_NOTES.md) · [Zmiany](CHANGELOG.md)

Struktura: `components/gc_core` (przenośny rdzeń + testy hosta w `tests/`), `components/gc_platform` (ESP32-S3, płytka, sieć, commissioning), `main/`, `web/` (panel), `simulator/`, `scripts/`, `tools/mqtt-test/`, `docs/`; serwer: `server/backend` (Python), `server/frontend` (React), `shared/protocol` (schematy), `compose.yaml`.

---

## Pakiet startowy (oryginalny opis)

Specyfikacja i prompty dla własnego sterownika nawadniania. Ten pakiet **nie zawiera gotowego firmware'u**. Claude ma stworzyć kod, testy, symulator i obrazy na serwerze przed dostawą urządzenia.

## Start na serwerze
Prześlij `GardenControl_Claude_Starter.zip` na serwer do katalogu roboczego i wykonaj:

```bash
unzip GardenControl_Claude_Starter.zip
cd GardenControl
git init
claude --version
claude --help
```
Jeżeli to istniejące repozytorium, nie twórz drugiego; skopiuj pliki po sprawdzeniu konfliktów.

Zalecane: uruchom w sesji tmux (jeżeli zainstalowany) na dedykowanym koncie, w izolowanym środowisku bez dostępu do produkcyjnych usług i sekretów:

```bash
tmux new -s gardencontrol
claude --permission-mode acceptEdits "$(cat PROMPT_START.md)"
```

Odłącz: Ctrl+B, potem D. Powrót: `tmux attach -t gardencontrol`. Sprawdź na początku wymagane zgody na narzędzia. `acceptEdits` nie oznacza zgody na wszystkie polecenia shell; sesja może się zatrzymać na pytaniu o uprawnienia. Nie uruchamiaj globalnego bypass na swoim serwerze z homelabem. Jeżeli zależy Ci na pełnej pracy bez nadzoru, skonfiguruj dozwolone polecenia w odizolowanej VM według `claude --help` i dokumentacji używanej wersji; unikaj szerokich wildcardów i dostępu do hosta. Limity modelu, sesji i zasobów mogą przerwać pracę. Nie ma gwarancji zakończenia do jutra.

Jeżeli sesja się skończy, uruchom kolejną z poleceniem: „Przeczytaj CLAUDE.md i docs/STATUS.md, sprawdź stan Git i kontynuuj od następnego niewykonanego kroku PROMPT_START.md. Nie zaczynaj od nowa.”

## Pliki
- `CLAUDE.md` — trwałe instrukcje projektu, granice autonomii.
- `PROMPT_START.md` — pierwsza sesja, implementacja bez płytki.
- `PROMPT_HARDWARE.md` — kontynuacja po dostawie urządzenia.
- `docs/REQUIREMENTS.md` — pełny zakres P0–P2.
- `docs/HARDWARE.md` — wstępnie zweryfikowany profil sprzętowy.
- `docs/ARCHITECTURE.md` — architektura, stan i kontrakty.
- `docs/SAFETY.md` — inwarianty bezpieczeństwa.
- `docs/ROADMAP.md` — etapy i bramki odbioru.
- `docs/TESTING.md` — scenariusze host/HIL i odbiór.
- `docs/DEPLOYMENT.md` — build, symulator, flash i recovery.

Jutro użyj PROMPT_HARDWARE.md w tym samym repozytorium; przed podłączeniem elektrozaworów przejdź testy HIL. Oczekuj gotowości do testów, nie gwarantowanego wdrożenia produkcyjnego.

Źródła Claude Code: https://code.claude.com/docs/en/cli-reference oraz https://code.claude.com/docs/en/permission-modes .
