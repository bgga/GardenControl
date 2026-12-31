# Status projektu GardenControl

Ostatnia aktualizacja: 2026-12-31 (sesja 42: rysunki podłączenia i działania całego systemu, tylko dokumentacja; sesja 41: przepływomierz impulsowy, etap 1, ADR-063, firmware `0.7.0-rc.1`, na płytce liczy impulsy przy dmuchaniu, HIL-40 w toku; sesja 40: wydanie stabilne 0.6.0 firmware i wydanie 0.6.0 serwera, obraz sprawdzony na płytce; sesja 39: HIL-34 i HIL-37 zamknięte decyzją właściciela, ADR-062, przygotowanie wydania 0.6.0, firmware i serwer; wyświetlacz OLED na płytce, HIL-39 zamknięty, wydania pre-release `v0.6.0-rc.11` i `server-v0.6.0-rc.4`; sesja 36: audyt całego projektu, wszystkie 42 ustalenia poprawione w kodzie, ADR-058…060; scalone (PR #62, #63, #64); serwer `0.6.0-rc.4` na serwerze domowym, firmware `0.6.0-rc.7` na płytce, HIL-38 pass; noc pracy `0.6.0-rc.5` na płytce bez błędów; sesja 34: dowolny liniowy czujnik 4–20 mA, alarmy, Home Assistant, ADR-057, firmware `0.6.0-rc.5`, serwer `0.6.0-rc.2`, niewydane; sesja 33: ciśnienie w serwerze, historia i wykresy, ADR-055, automatyczne adresy modułów RS485, ADR-056, serwer `0.6.0-rc.1`, firmware `0.6.0-rc.4`; sesja 32: czujnik ciśnienia 4–20 mA, ADR-054, wersja `0.6.0-rc.3`; sesja 31: deszcz przerywa program z harmonogramu, ADR-053, wersja `0.6.0-rc.2`; sesja 30: RS485, etap 1, ADR-052, wersja `0.6.0-rc.1`; sesja 29: przygotowanie wydania 0.5.0, firmware i serwer; sesja 28: HIL-28, HIL-29 i HIL-30 na płytce, ADR-050; sesja 27: panel sterownika w stylu serwera, ADR-049, wersja `0.5.0-rc.7`; sesja 26: mapa ogrodu z informacjami, serwer 0.5.0-rc.2; sesja 25: czytelny widok sterownika w serwerze; sesja 24: dni podlewania, okres w roku, korekta miesięczna i sekcji, ADR-047/048, wersja `0.5.0-rc.6`; sesja 23: aktualizacja firmware przy włączonym MQTT, ADR-046, wersja `0.5.0-rc.5`; sesja 22: przycisk uzbrojenia i kolory diody dla trybów, ADR-045, wydanie `v0.5.0-rc.4` (pre-release); sesja 21: serwer — domyślnie najnowszy stabilny firmware, usuwanie obrazów, gałąź `feat/server-firmware-defaults-delete`; sesja 20: opóźnienia i utrata wiadomości MQTT w czasie podlewania, ADR-044, wydanie `v0.5.0-rc.3` (pre-release); sesja 19: szybki test sekcji, Cycle & Soak z przeplataniem, liczniki eksploatacyjne, ADR-041…043, wydanie `v0.5.0-rc.2` (pre-release); sesja 18: uzbrojenie i wznowienie po zaniku zasilania, ADR-040, wydanie `v0.5.0-rc.1` (pre-release); sesja 17: osobne wersje i wydania serwera i firmware, ADR-038; sesja 16: podstrony w panelu sterownika, wydania `v0.4.2` i `v0.4.3` (pre-release); sesja 15: raport HIL 0.4.1 i wydanie stabilne `v0.4.1`; sesja 14: przegląd dokumentacji; sesja 13: sesja stołowa 3, wydania `v0.4.0` (stabilne) i `v0.4.1` — wyniki w [`HARDWARE_VALIDATION.md`](HARDWARE_VALIDATION.md) rozdz. 5)

- **Wydanie stabilne firmware: 0.6.0** (tag `v0.6.0`, *Latest*, Promote 2026-12-27), raport [`hil-reports/0.6.0.json`](hil-reports/0.6.0.json): HIL-34…39 na wersjach 0.6.0-rc, część punktów niewykonana na płytce (ADR-062), obraz sterownika z wydania sprawdzony na płytce, ograniczenia HIL-04 i ADR-050. Poprzednie stabilne: 0.5.0 (Promote 2026-12-19, raport [`hil-reports/0.5.0.json`](hil-reports/0.5.0.json)), 0.4.1 (Promote 2026-12-14) i 0.4.0 (Promote 2026-12-13). Bramka HIL 0.4.0: raport [`hil-reports/0.4.0.json`](hil-reports/0.4.0.json) — 26 testów PASS, HIL-04 przyjęte jako ograniczenie (ADR-035), HIL-13 (Modbus) poza zakresem; HIL-11, 18, 22 i 26 zamknięte decyzją właściciela w zakresie opisanym w tabeli HIL; HIL-07, 24 (FAULT) i 25 (alarm krytyczny) na obrazie testowym (ADR-036). Wszystkie testy bez obciążeń — próba z wodą jeszcze się nie odbyła.
- **Wydanie serwera: 0.6.0** (tag `server-v0.6.0`, 2026-12-27, zwykłe wydanie bez bramki HIL, ADR-038), działa na serwerze domowym. Poprzednie: 0.5.0 (2026-12-19).
- **0.4.1:** status sprzętu `HIL_VALIDATED` z raportów HIL (ADR-037) i poprawki Promote; kod sterowania jak w 0.4.0. Raport [`hil-reports/0.4.1.json`](hil-reports/0.4.1.json) (2026-12-14): wyniki przeniesione z 0.4.0, obraz sterownika z wydania sprawdzony na płytce (10,5 h pracy, test sekcji 1–8, program z harmonogramu, diagnostyka bez błędów), commissioning 0.4.1 nie uruchomiony — zamknięte decyzją właściciela (`board_checked_images`: `controller`).
- **0.4.3 (pre-release, zastąpiona przez 0.5.0):** podstrony w zakładkach Konfiguracja (od 0.4.2) i System panelu sterownika (sesja 16);
  kod sterowania, API i format konfiguracji jak w 0.4.1. Wydania pre-release zostają takie do własnego raportu HIL
  i Promote; obraz zgłasza `HIL_VALIDATED` z raportem 0.4.1 (ADR-037). Decyzja właściciela: pre-release do wgrania
  po każdej porcji zmian, wydanie stabilne (noc pracy, raport HIL, Promote) raz w tygodniu, w niedzielę, jeśli
  bramka HIL jest zaliczona (od 2026-12-17). Pierwsze, 0.5.0, przyspieszone przez właściciela na sobotę 2026-12-19.
- **Na płytce:** `v0.6.0` (wgrany z serwera 2026-12-27), przed nim `0.6.0-rc.11` (lokalny build, wgrany z panelu 2026-12-22; wyświetlacz OLED działa, 74 h 50 min bez restartu, HIL-39 pass), przed nim `0.6.0-rc.7` (lokalny build, wgrany z panelu 2026-12-21; 21 h 43 min bez błędów, HIL-35, HIL-36 i HIL-38 pass), przed nim `0.6.0-rc.5` (lokalny build, wgrany z panelu 2026-12-19; czujnik ciśnienia działa bez ponownej konfiguracji, do 2026-12-20 14 h 16 min bez restartu i bez błędów, HIL-37 w toku), przed nim `0.6.0-rc.4` (lokalny build, 2026-12-19; moduł RS485 pod adresem 2, czujnik ciśnienia działa), przed nim `0.6.0-rc.3`. Wcześniej `v0.6.0-rc.1` (2026-12-19; RS485 bez modułu: port działa, wyszukiwanie bez błędów). Wcześniej `v0.5.0` (wgrany z serwera 2026-12-19), `v0.5.0-rc.7` (2026-12-17; HIL-28, HIL-29 i HIL-30 pass; do 2026-12-19 10:02 ponad 37 h bez restartu), `v0.5.0-rc.6` (2026-12-17, z panelu przy połączonym MQTT — HIL-33 pass), `v0.5.0-rc.5` (2026-12-17, z serwera), `v0.5.0-rc.4` (2026-12-16) i `v0.5.0-rc.3` (2026-12-15, 36 h 46 min bez błędów, HIL-31 pass). Wcześniej `v0.5.0-rc.1` (2026-12-14, „działa”; HIL-28 odłożony, bez wydania stabilnego) i 0.4.1 (hash ELF z diagnostyki zgodny z obrazem wydania). Zawory nadal odłączone; przed ich podłączeniem obowiązkowe niezależne odcięcie zasilania zaworów (ADR-031, SAFETY.md).
- **RS485 (sesja 30, ADR-052):** magistrala tylko do odczytu, wyszukiwanie modułów i zakładka w panelu; pre-release
  `v0.6.0-rc.1`. Na płytce moduł Waveshare 25821 wykryty i odczytywany (2026-12-19), HIL-34 zamknięty 2026-12-26 bez prób z przewodami (ADR-062).
- **Czujnik ciśnienia (sesja 32, ADR-054):** odczyt w barach w panelu, wersja `0.6.0-rc.3`. Na płytce 1,61 bar przy
  1,6 bar na manometrze pompki (2026-12-19), HIL-36 zamknięty przez właściciela 2026-12-21 z jednym porównaniem. Historia i wykresy
  w serwerze 0.6.0-rc.1 (sesja 33, ADR-055).
- **Dowolny czujnik 4–20 mA (sesja 34, ADR-057):** 13 profili z własną skalą, do 16 czujników, wygładzanie, alarmy progowe,
  MQTT/Home Assistant, edycja w panelu i z serwera. Pre-release `v0.6.0-rc.5` i `server-v0.6.0-rc.2` (2026-12-19, PR #60). Host, symulator i kompilacja; na płytce działają: aktualizacja z istniejącym czujnikiem, własna skala, alarm i utrata modułu; HIL-37 zamknięty 2026-12-26 bez prób z przewodami (ADR-062).
- **Deszcz w trakcie programu (sesja 31, ADR-053):** pre-release `v0.6.0-rc.2`; na płytce program
  przerwany po 60 s deszczu (2026-12-19), HIL-35 pass (2026-12-21, 0.6.0-rc.7; punkt 3 w skróconym zakresie).
- **Przepływomierz (sesja 41, ADR-063):** l/min, suma litrów, kalibracja, MQTT/HA, wersja `0.7.0-rc.1` (niewydana). Host, symulator i kompilacja;
  na płytce próba z dmuchaniem w porządku, HIL-40 w toku, dokładność z wodą niesprawdzona. Alarmów i litrów na sekcję nie ma.
- **Wersje:** firmware — `VERSION` (0.7.0-rc.1, niewydana; wydanie stabilne 0.6.0, 2026-12-27), tagi `vX.Y.Z`; serwer — `server/VERSION` (0.6.1-rc.2, niewydana, zależności interfejsu i sekcja `flow` na liście lokalnych; wydanie 0.6.0, 2026-12-27), tagi `server-vX.Y.Z`, `release-server.yml`, `server/CHANGELOG.md` (ADR-038, sesja 17).
- **Po zaniku zasilania (sesja 18, ADR-040):** opcjonalne ponowne uzbrojenie i dokończenie przerwanego podlewania
  (decyzja właściciela; domyślnie wyłączone, limit 60 min). Zaimplementowane i sprawdzone na hoście i w symulatorze;
  na płytce HIL-28 pass z przyjętym ograniczeniem (2026-12-17, ADR-050). Pierwszy pre-release: `v0.5.0-rc.1`.
- **Szybki test, Cycle & Soak, liczniki (sesja 19, ADR-041…043):** decyzje potwierdzone przez właściciela
  2026-12-15. Pierwszy pre-release: `v0.5.0-rc.2`; na płytce HIL-29 i HIL-30 pass (2026-12-17).
- **MQTT w czasie podlewania (sesja 20, ADR-044):** opóźnienia 25–30 s i utracone stany (serwer pokazywał zakończony
  program jako „pracuje”). Poprawka w pre-release `v0.5.0-rc.3`; na płytce HIL-31 pass.
- **Przycisk uzbrojenia i kolory trybów (sesja 22, ADR-045):** pre-release `v0.5.0-rc.4`; na płytce HIL-32 pass
  (2026-12-17).
- **Harmonogram i korekty (sesja 24, ADR-047/048):** w `0.5.0-rc.6`; host i symulator, na płytce sprawdzona
  korekta miesięczna (2026-12-17), reguły dni i okres w roku — nie.

## Fazy sesji 1
| Faza | Zakres | Stan |
|---|---|---|
| 0 | Audyt źródeł, profil sprzętu, toolchain, ADR | ukończona |
| 1 | Rdzeń: model, walidacja, silnik, SafeOutputs, scheduler, TZ, fake HAL, testy | ukończona |
| 2 | Adapter Waveshare (TCA9554, DI, PCF85063, W5500, NVS), build esp32s3, commissioning | ukończona (bez HIL) |
| 3 | API/auth/konfiguracja, WWW, MQTT/HA, sieć na urządzeniu | ukończona (urządzenie: tylko kompilacja) |
| 4 | Symulator, testy E2E, artefakty `dist/`, skrypty, dokumentacja | ukończona |
| 5 | P1: trwała historia, deszcz, wejście STOP, Modbus RTU (rdzeń + symulator) | ukończone; przepływ, SD, OTA — nie rozpoczęte |

## Sesja 2 — audyt v0.1.0 → 0.2.0
| Krok | Stan |
|---|---|
| Audyt przez 6 niezależnych subagentów (architektura/licencje; bezpieczeństwo nawadniania, restarty, zasilanie; pamięć i współbieżność; API/WWW/MQTT i wydajność WWW; harmonogramy; sprzęt Waveshare i RS485) | ukończony — 95 ustaleń + 1 z symulacji awarii, [`AUDIT_REPORT.md`](AUDIT_REPORT.md) |
| Nieblokujący Modbus w osobnym zadaniu FreeRTOS, wyjścia zewnętrzne zablokowane | ukończony (ADR-023), na urządzeniu domyślnie wyłączony, tylko kompilacja |
| Poprawki ustaleń Wysokich i Średnich | ukończone poza: HW-1 (sprzętowe), częściowo MEM-2, API-3, RS485-4/5/6; LIC-1 zamknięte w sesji 4 (Apache-2.0, ADR-029) |
| Rozszerzona regresja + symulacje awarii | ukończone (rozdz. „Wyniki testów”) |
| Czysty build, `dist/0.2.0`, weryfikacja zgodności z końcowym commitem | ukończone |

## Sesja 3 — architektura hybrydowa (gałąź `feature/hybrid-server`)
| Krok (kolejność właściciela) | Stan | Dowód |
|---|---|---|
| 1. Dokończenie audytu firmware | ukończone: regresja na `HEAD`, kontrolny build bajtowo identyczny z `dist/0.2.0`, RELEASE_NOTES 0.2.0 | commit `88aef9a` (master) |
| 2. Wersja do testów sprzętowych zachowana | tag `v0.2.0`, `master` bez zmian kodu | — |
| 3. Dokument architektury hybrydowej | ukończony | `docs/HYBRID_ARCHITECTURE.md`, ADR-024, ADR-026, ADR-027 |
| 4. Protokół komunikacyjny | ukończony: `proto` 1 (meta, event, tokeny API, `boot_id`, rozszerzony `cmd_result`), schematy JSON | `docs/PROTOCOL.md`, ADR-025, `shared/protocol/`, commit `8320bd8` |
| 5. Backend | ukończony (FastAPI, SQLite) | `server/backend`, commit `0fd0f48` |
| 6. Frontend | ukończony (React, TS, Tailwind, komponenty shadcn/ui, ECharts, PWA, PL/EN, jasny/ciemny) | `server/frontend`, commit `da9b9a4` |
| 7. Integracja z symulatorem | ukończona (`--device-id`, 2 symulatory) | `tests/integration/test_server_sim.py` |
| 8. Docker Compose | obrazy zbudowane i uruchomione na hoście za zgodą właściciela (2026-12-11): profil `sim` działa, profil `mqtt` sprawdzony; nakładka Traefik tylko zwalidowana (na hoście brak Traefika) | `compose.yaml`, `compose.traefik.yaml`, `server/Dockerfile`, commity `b64765b`, rozdz. „Docker” w wynikach |
| 9. Testy integracyjne | ukończone, PASS ×3 | rozdz. „Wyniki testów — 0.3.0-dev” |
| 10. Awarie sieci, brokera i serwera | ukończone w symulatorze, PASS | jw. |
| 11. Dokumentacja i roadmapa | ukończone | `docs/SERVER.md`, ROADMAP, TESTING, SAFETY, HIL |

## Sesja 4 — CI/CD (gałąź `feature/ci-cd`, od `feature/hybrid-server`)
| Wymaganie | Realizacja | Weryfikacja lokalna (rzeczywiste przebiegi) |
|---|---|---|
| Testy jednostkowe firmware, ASan, UBSan, TSan | `ci.yml` host-tests (macierz 3 wariantów, GCC 14) → `scripts/test.sh --only …` | `GC_TEST_STRICT=1 scripts/test.sh`: 120/120 ×3 |
| Kompilacja controller + commissioning | `ci.yml` firmware (cache ESP-IDF), `release.yml` (świeży toolchain) | build kontrolny: oba obrazy bajtowo identyczne z `dist/0.3.0-dev` (zmiany w źródłach firmware to wyłącznie komentarze `NOLINT`) |
| Testy backendu i frontendu | pytest; vitest (nowe: 15 testów) + tsc + build | 32 passed; 15 passed; tsc czysty; build OK |
| Integracja MQTT z izolowanym brokerem | `ci.yml` mqtt-integration (amqtt na 127.0.0.1) | E2E MQTT PASS, E2E serwera PASS |
| Analiza statyczna | `scripts/lint.sh`: ruff, shellcheck, clang-tidy, actionlint, zizmor, przypięcia, compose; CodeQL | LINT PASSED (19 ustaleń ruff i 6 clang-tidy przejrzanych: poprawione lub oznaczone z uzasadnieniem) |
| Podatności i sekrety | gitleaks (PR/push/codziennie), osv-scanner (blokady + obraz z bramką), dependency review, CodeQL | historia 42+ commitów bez wycieków; blokady bez podatności; obraz po `apt-get upgrade`: 0 blokujących (przed: 11 — OpenSSL, glibc, util-linux…) |
| Obraz Docker | build + smoke test (read-only, cap_drop, uid≠0, healthy) + skan | `docker_smoke.sh` PASS ×3 |
| GHCR po zatwierdzonym merge do master | `ci.yml` publish-image (`edge`, `sha-…`, SBOM, atestacja, środowisko `ghcr`) | na GitHubie: opublikowane po merge'u, atestacja zweryfikowana |
| GitHub Releases z tagów + binaria, manifest, SHA256, paczki | `release.yml` + `scripts/package_release.py` | paczka 0.3.0-dev: `sha256sum -c` OK, compose paczki serwera zwalidowany; **workflow nie uruchomiony** |
| Instalator ESP Web Tools (Pages) | `pages.yml` + `scripts/build_installer.py` + `installer/` | strona z `dist/0.2.0` i `dist/0.3.0-dev` w przeglądarce: ESP Web Tools 10.5.2 ładuje się, blokada przycisków działa; **bez flashowania** |
| Cache, ścieżki, minimalne uprawnienia, przypięte akcje, brak sekretów | rozdz. 1–3 `docs/CI_CD.md` | zizmor online: 0 ustaleń; 16 akcji: tag = SHA, podpis zweryfikowany, na gałęzi głównej |
| Brak automatycznej wersji stabilnej / wdrożenia | pre-release zawsze; `promote-release.yml` z bramką HIL; brak `latest`, brak deployu | `check_hil_report.py`: raport poprawny → PASS, błędny/brak → odmowa |
| Lokalna kompilacja bez Actions | wszystkie joby = skrypty repo | `scripts/setup-dev.sh` od zera (narzędzia: SHA-256 OK) |

Przy okazji (wykryte przez nowe kontrole): 35 kodów błędów backendu bez tłumaczeń w UI serwera (dodane PL/EN), walidacja przez `assert` w serwerze (zastąpiona), `atoi` w argumentach symulatora (ścisła walidacja), znane podatności OpenSSL/glibc w obrazie (aktualizacje Debiana w Dockerfile), wyścig SIGPIPE w smoke teście.

**Licencja i dokumentacja (sesja 4, część 2):** Apache-2.0 (`LICENSE`, `REUSE.toml`, ADR-029); nowe `README.md` ze zrzutami ekranu z symulatora (`docs/images/`, statystyki na danych demonstracyjnych), indeks `docs/README.md`, `SECURITY.md`, `CONTRIBUTING.md`; pliki przeniesione do `docs/` (`AUDIT_REPORT.md`, `releases/0.2.0.md`, `development/`).

**Pierwszy przebieg na GitHubie (2026-12-11, run 48731466501, commit `92899ff`): wszystkie joby zielone, `ci-ok` success** — testy hosta Debug/ASan+UBSan/TSan (GCC 14, `vm.mmap_rnd_bits=28`, 120/120), integracja MQTT, pytest, UI, analiza statyczna, skany, obrazy Docker ze smoke testem i skanem, instalator, build firmware (4 min bez cache). Obrazy firmware z CI są **bajtowo identyczne** z lokalnym `dist/0.3.0-dev` (controller `9fcb03f4…`, commissioning `ac766804…`, bootloader, partycje, `ota_data`) — niezależne potwierdzenie odtwarzalności buildu. Push odblokowany po zmianie uprawnień tokenu przez właściciela.

**Scalenie do `master` (2026-12-11, za zgodą właściciela, commit `76a2a30`):** CI, CodeQL i Security na `master` zielone. Pierwszy przebieg na `master` ujawnił błąd: job publikacji obrazu był pomijany (niejawne `success()` wymaga sukcesu wszystkich zależności przechodnich, a *Dependency review* jest przy pushu zawsze pominięty; ten sam problem w jobie `pages` wydania dla tagów bez serwera) — poprawione (`c87e91f`). Po poprawce: obraz `ghcr.io/bgga/gardencontrol-server:edge` (+ `sha-c87e91f…`) opublikowany, pakiet dostępny publicznie (pobranie manifestu bez logowania), SBOM i provenance BuildKit w indeksie, `gh attestation verify` → SLSA provenance v1 podpisana przez `ci.yml` z `refs/heads/master`.

**Nie zweryfikowane jeszcze na GitHubie:** Release, Pages, Promote (uruchamiane tagiem lub ręcznie). Pierwszy przebieg może ujawnić różnice środowiska runnera (np. obecność `g++-14`, czasy testów TSan), które trzeba będzie poprawić.

## Sesja 5 — porządki (2026-12-11)
- **CI na PR-ach Dependabota czerwone.** PR #3 (`node` 24.21.0 → 24.23.0 w `server/Dockerfile`, run 48735914063): obrazy, analiza statyczna, gitleaks i osv-scanner zielone; job *Dependency review* kończy się `Forbidden` (to pierwszy PR w repozytorium — przy pushu ten job jest pomijany), więc `ci-ok` = failure. Przyczyna: w repozytorium wyłączony **Dependency graph** — `GET /repos/bgga/GardenControl/dependency-graph/sbom` i `…/dependency-graph/compare/<base>...<head>` zwracają 404 także bez uwierzytelnienia; Dependabot alerts (`/vulnerability-alerts` → 404) i Private vulnerability reporting (`enabled: false`) też wyłączone. Kodu workflowu nie zmieniano. **Naprawione przez właściciela tego samego dnia:** Dependency graph, Dependabot alerts i Private vulnerability reporting włączone (`dependency-graph/sbom` → 200, `private-vulnerability-reporting` → `enabled: true`; stanu Dependabot alerts token nie odczyta — endpoint wymaga *Administration*); po ponowieniu nieudanych jobów (próba 2) *Dependency review* i `ci-ok` na PR #3 zielone.
- Usunięte 5 starych katalogów roboczych subagentów audytu (`.claude/worktrees/agent-*`, gałęzie `worktree-agent-*` wskazywały `1898def`, zawarty w `master`). Ich niezacommitowane sondy audytowe (źródła + diffy, bez artefaktów builda) zarchiwizowane w `backups/audit-worktrees-2026-12-11.tar.gz` (ignorowany przez Git). `.claude/worktrees/` dodane do `.gitignore`.
- Odwołania do gałęzi sprzed scalenia poprawione w `README.md`, `CHANGELOG.md`, `docs/HYBRID_ARCHITECTURE.md`, `docs/ROADMAP.md` (H8), tym pliku. ADR-y bez zmian (zapis historyczny).
- **Ruleset `master` aktywny** (właściciel, 2026-12-11; sprawdzony przez API): pusta lista obejść, PR wymagany z 0 zatwierdzeń, wymagany status `ci-ok` (GitHub Actions), blokada force-push i usuwania. Bezpośredni push na `master` nie jest już możliwy — zmiany wyłącznie przez PR.
- **Token agenta rozszerzony przez właściciela:** `gh pr create` i `gh run rerun` działają (bez *Administration*). Pierwszy PR w nowym trybie: #4 (te porządki) — `ci-ok` zielone, do scalenia blokowany do czasu zielonego CI (`mergeStateStatus: BLOCKED` → `CLEAN`).
- Nie zmieniono: kodu firmware ani serwera. Workflowy: tylko `NODE_VERSION` 24.21.0 → 24.23.0 (PR #5, po PR #3 z obrazem `node:24.23.0`).
- **Serwer w Dockerze dostępny w LAN** (decyzja właściciela 2026-12-11: „na razie tylko lokalnie, możemy wystawić do LAN”): lokalny, nieśledzony `.env` (0600) — `GC_HTTP_BIND=<adres LAN hosta>`, `GC_ALLOWED_HOSTS=<adres LAN>,<nazwa hosta>` i zmienne brokera profilu `sim`; odtworzony wyłącznie kontener `server` (wolumen `gcdata` zachowany). Sprawdzone: `http://<adres LAN>:8088/api/health` → `ok`, `mqtt_connected: true`; UI 200; obcy nagłówek `Host` → 400 `forbidden_host`; `127.0.0.1:8088` już nie nasłuchuje. Zwykłe HTTP bez TLS — tylko zaufana sieć; adres z DHCP (jeśli się zmieni, kontener nie wystartuje — zalecana rezerwacja w routerze). Panel symulatora nadal tylko `127.0.0.1:18080`.

## Sesja 6 — audyt 0.3.0-dev i alerty CodeQL (2026-12-11, gałąź `fix/code-scanning`)
Pełny raport: [`AUDIT_0.3.0-dev.md`](AUDIT_0.3.0-dev.md). 27 ustaleń: 1 wysokie, 5 średnich, 14 niskich, 7 informacyjnych; naprawione 22, częściowo 2, backlog 3. 9 alertów CodeQL: 6 poprawionych w kodzie, 3 fałszywe alarmy w symulatorze (do odrzucenia na GitHubie — wymaga zgody właściciela).
- **A-1 (wysokie, firmware 0.3.0-dev):** token API (serwer) mógł zmienić funkcję wciśniętego wejścia STOP, uzbroić sterownik i włączyć sekcję; A-2 — przekierować MQTT i przejąć hasło brokera. Teraz sekcje `inputs`, `master`, `limits`, `network`, `mqtt` i `config/reset` tylko z lokalną sesją (`403 session_required`). Test na kodzie sprzed poprawki: 200 i uzbrojenie. **`v0.2.0` nie jest dotknięty** (brak tokenów API).
- Serwer: DoS żądaniem `chunked` bez logowania (B-1), WebSocket po odebraniu dostępu (B-2), sekret webhooka dla viewera i w kopii bez sekretów (B-3) i 9 niższych — naprawione z testami (`tests/test_audit_b.py`, `tests/test_static.py`).
- Bramka wydań: od 0.3.0 wymaga HIL-21…23, sprawdza pliki wydania i obrazy w zip, atestację z `release.yml` (A-3, A-4).
- Commity: `d335d30` (CodeQL), `07f66a1` (firmware), `445b26d` (serwer), `33ad09c` (bramka), `2ecfb42` (raport). Nic nie wypchnięto.
- Testy (`GC_TEST_STRICT=1 scripts/test.sh`, 2026-12-11): `gc_tests` **123/123** ×3 (Debug, ASan+UBSan, TSan), symulacje awarii ALL PASS, E2E MQTT PASS, pytest **57 passed**, E2E serwera PASS, vitest **17/17**, `tsc` czysty. `scripts/lint.sh`: LINT PASSED (python, shell, cpp, workflows, compose, docs).
- Build ESP32-S3 (`scripts/build.sh`, 0 ostrzeżeń): sterownik 0xc4830 B (74% wolne), commissioning 0x6d1f0 B (86% wolne). `dist/0.3.0-dev` odświeżony: sterownik `3dd8a3914f285e7cbc2a4fa7f9777b9c08466f601b30b0f71c03a0d4e67aae13`, commissioning `ac766804…` bez zmian (bajtowo jak z `f0ca748` — obraz nie zawiera hasha commitu). Poprzednie `dist/0.3.0-dev` (z `f0ca748`) skopiowane do katalogu tymczasowego sesji.
- Weryfikacja ręczna: plik `auth` symulatora 0600 przy umask 022; bramka HIL na paczce z `dist/0.3.0-dev` (HIL-01…20 → odmowa, HIL-01…23 → PASS, zmieniony plik → odmowa).
- Docker na hoście (za zgodą właściciela): obrazy serwera i symulatora przebudowane z `e42d3e3`, kontenery profilu `sim` odtworzone (dane w wolumenach zachowane). Sprawdzone na serwerze w LAN: `health` ok, MQTT połączone, logowanie, symulator przyjęty i `online`, żądanie `chunked` 2 MiB → 413, zakres kalendarza do roku 287 000 → 422, `mem_limit` 512 MiB i `pids_limit` 256 aktywne.
- CI na PR #6: 20 jobów zielonych (w tym CodeQL, ASan/TSan, build firmware); CodeQL na gałęzi PR: 0 otwartych alertów. Alerty #4–#6 (fałszywe, symulator) odrzucone na GitHubie z uzasadnieniem.
- Po scaleniu PR #6 (`eca92cf`): CI, CodeQL i Security na `master` zielone; alerty CodeQL: 0 otwartych (#1–#3, #7–#9 „fixed”). Job publikacji obrazu w GHCR czerwony 2× z powodu błędu 500 zewnętrznego dziennika Sigstore (Rekor) przy tworzeniu atestacji — obraz `edge` (`eca92cf`, `sha256:13ce8598…`) wypchnięty, **bez atestacji pochodzenia**; do ponowienia (*Re-run failed jobs*), gdy Sigstore wróci. **Nieaktualne:** po scaleniu PR #8 obraz `edge` z `497e604` ma atestację (sesja 7).
- Audytorzy pracowali na `git archive` w katalogu tymczasowym (ich worktree zniknęły po przerwaniu limitem API); sondy poza repozytorium, nic nie trafiło do głównego drzewa.

## Sesja 7 — odświeżenie UI/UX panelu serwera (2026-12-11, gałąź `feature/ui-refresh`)
- Zakres: tylko `server/frontend`. Backend, firmware i panel sterownika (`web/`) bez zmian. Zasady w [`server/frontend/DESIGN.md`](../server/frontend/DESIGN.md), lista zmian w `CHANGELOG.md`.
- Najważniejsze zmiany:
  - nowe tokeny jasne i ciemne, kolor `water` dla trwającego podlewania;
  - lokalna czcionka (OFL-1.1, licencja w `public/licenses/`);
  - nawigacja grupowana, na telefonie arkusz „Więcej”;
  - pulpit z KPI i kartami sterowników z odliczaniem;
  - start sekcji w minutach;
  - statystyki jako dwa wykresy jednoosiowe z paletą zwalidowaną skryptem skilla *dataviz* (CVD ΔE 16.9, kontrast vs karta, oba motywy);
  - przetłumaczone typy zdarzeń w historii.
- Naprawione przy okazji:
  - licznik alarmów w menu bocznym zawsze pokazywał 0 (regresja z sesji 6: `Object.values` na `Map`);
  - na telefonie historia i kalendarz rozpychały całą stronę w poziomie (karta bez `min-w-0` w siatce).
- Weryfikacja (2026-12-11):
  - `tsc --noEmit` czysty, vitest **17/17**, `GC_TEST_STRICT=1 scripts/test.sh --only frontend` PASS, `scripts/lint.sh` PASS;
  - `npm run build`: główna paczka 392 KB / 117 KB gzip (było 369 / 112), CSS 47 / 11 KB gzip (było 27 / 6), statystyki 541 / 183 KB gzip (było 538 / 182), czcionka 27 KB latin + 22 KB latin-ext (woff2);
  - Playwright na serwerze deweloperskim Vite z proxy do serwera w LAN i symulatora: zrzuty 1366 px i 390 px w obu motywach, uzbrojenie i ręczny start sekcji z UI (odliczanie na pulpicie i stronie sterownika), konsola bez błędów, na telefonie `scrollWidth` = 390 px na wszystkich 9 stronach.
- Zrzuty „przed/po” w `.playwright-mcp/ui/` (ignorowane przez Git).
- Docker na hoście (za zgodą właściciela): przebudowany i odtworzony tylko kontener `server`; symulator i jego broker bez zmian.
  - Poprzedni obraz zachowany jako `gardencontrol-server:0.3.0-dev-pre-ui-refresh` (powrót: przetagowanie i `docker compose --profile sim up -d --no-deps server`).
  - Sprawdzone: `health` ok, MQTT połączone, serwowane te same pliki co build lokalny, licencja czcionki dostępna (200).
  - Właściciel obejrzał nowy wygląd w LAN i zaakceptował go.
- PR #8 scalony (`497e604`). CI, CodeQL i Security na `master` zielone. Publikacja do GHCR z atestacją przeszła (awaria Sigstore minęła): `ghcr.io/bgga/gardencontrol-server:edge`, digest `d2efa218…`, SLSA provenance z `ci.yml@refs/heads/master`, commit `497e604`. Sprawdzone przez `gh attestation verify --signer-workflow`. Nieudany przebieg z sesji 6 nie wymaga już ponawiania.
- Kolejny krok (gałąź `feature/ui-icons-readme`):
  - ikony PWA z nowym logo;
  - nowe zrzuty README z lokalnego środowiska demo (dwa symulatory, osobny serwer na `127.0.0.1:18088` z bazą w katalogu tymczasowym, dosiana historia cykli tylko do zrzutu statystyk);
  - poprawka czcionki blokowanej przez CSP i kontrola `scripts/ci/check_ui_csp.py` w CI. Błąd był też w obrazie z `497e604`, więc kontener w LAN wymaga przebudowy po scaleniu.

## Sesja 8 — lokalna sygnalizacja: dioda RGB i brzęczyk (2026-12-11, gałąź `feature/local-signals`)
- Decyzja właściciela: zaimplementować obsługę diody RGB i brzęczyka przed HIL (P1) i zaktualizować dokumentację. Projekt: ADR-030.
- Zakres:
  - `gc_core`: `signals.hpp/.cpp` (planner, runner), sekcja konfiguracji `signals`, haki API `signals_status` i `signals_test`.
  - Firmware: `SignalHw` (RMT i LEDC) w `drivers.cpp`, gaszenie diody w `board_early_init()`, zadanie `gc_signals` (priorytet 2), Kconfig, polecenia `led` i `beep` w commissioning.
  - Symulator, panel `web/` (pulpit, konfiguracja, System), dokumentacja: API, HARDWARE, HARDWARE_VALIDATION (HIL-15 doprecyzowany, nowe HIL-24 i HIL-25), SAFETY, ARCHITECTURE, DECISIONS, REQUIREMENTS, ROADMAP (H10), TESTING, FIRST_FLASH, CI_CD, README, CHANGELOG.
  - Bramka `check_hil_report.py`: od 0.3.0 wymagane HIL-21…25.
- Testy i build (2026-12-11):
  - `gc_tests` 136/136, w tym 13 nowych.
  - Build ESP32-S3 (`scripts/build.sh`): 0 ostrzeżeń. Sterownik 0xcbd80 B (wcześniej 0xc4830, +29 KB na sterowniki RMT i LEDC), commissioning 0x726f0 B (wcześniej 0x6d1f0).
  - Symulator przez REST: stan `standby`, test (kolory i dźwięk), STOP (czerwona 2 s i dźwięk), licznik dźwięków 2. `PUT config` z `signals` zapisany; cisza od = do odrzucona (`422`, `signals.quiet_end: same_as_start`).
  - Panel w przeglądarce (Playwright): wskaźnik na pulpicie, sekcja konfiguracji, przycisk testu, konsola bez błędów.
  - Pełna regresja `GC_TEST_STRICT=1 scripts/test.sh`: `gc_tests` 136/136 ×3 (Debug, ASan+UBSan, TSan), `node --check`, symulacje awarii ALL PASS, E2E MQTT, pytest 57, E2E serwera, vitest 17 — ALL HOST TESTS PASSED. `scripts/lint.sh`: LINT PASSED (clang-tidy wykrył powtórzone gałęzie `switch` w `signals.cpp` — poprawione).
- Niezweryfikowane sprzętowo:
  - kolejność kolorów (GRB według noty katalogowej), widoczność przy 15 % — sesja 10: na płytce RGB, poprawione;
  - typ brzęczyka i najlepsza częstotliwość (domyślnie 2700 Hz) — sesja 10: PWM, najlepiej 4000 Hz, poprawione;
  - stan GPIO46 przy starcie.
  - Wszystko to sprawdzą HIL-15, HIL-24 i HIL-25.

## Sesja 9 — skille Claude Code dla projektu (2026-12-12, gałąź `feature/claude-skills`)
- Prośba właściciela: skille, które ułatwią pracę z projektem i zmniejszą zużycie tokenów.
- Sześć skilli w `.claude/skills/`, opisanych w [`development/AI_WORKFLOW.md`](development/AI_WORKFLOW.md). Każdy ma krótki opis; szczegóły i skrypty ładują się dopiero przy użyciu.
- Skrypty sprawdzone na żywo:
  - `checks.py`: plan dla zmian względem `master` i uruchomienie lintu;
  - `scan_staged.sh`: wykrył próbny plik z adresem LAN, zwrócił kod 1;
  - `sim.sh`: start, `GET status`, zatrzymanie, port zamknięty;
  - `demo_env.py` + `seed_demo_runs.py` (147 przebiegów) + `readme_shots.js` + `ui_audit.js`: 9 stron, bez przewijania w poziomie, bez błędów konsoli i czcionek;
  - demo zatrzymane, porty zamknięte.
  - `redeploy.sh` nieuruchamiany (wymaga zgody właściciela); powtarza kroki ręcznej przebudowy z sesji 7.
- `ruff.toml`: wykluczenie zawężone do `.claude/worktrees`, a skrypty skilli dostały reguły per-plik jak harnessy testowe. `scripts/lint.sh` sprawdza je shellcheckiem.

## Stan funkcji
Poziomy (ROADMAP): not implemented / implemented / host-tested / compiled / hardware-validated. „Symulator” = sprawdzone ręcznie lub testem E2E w symulatorze na tym samym rdzeniu.

Kolumna „Stan” w tabeli to zapis z sesji 1–6 (0.1.0…0.3.0-dev), sprzed testów na płytce. Stan 2026-12-19 dla 0.5.0:
- **hardware-validated (bez obciążeń):** funkcje P0 tabeli w zakresie raportów HIL oraz dodane później: dioda i brzęczyk,
  OTA z panelu i z serwera, Wi-Fi i PSRAM, zanik zasilania, szybki test, Cycle & Soak, liczniki, przycisk uzbrojenia,
  MQTT z serwerem. Wyjątki i ograniczenia: [`HARDWARE_VALIDATION.md`](HARDWARE_VALIDATION.md), rozdz. 4 i 5.
- **zaimplementowane, na płytce niesprawdzone:** statyczny adres IP, reguły dni i okres w roku, przerwana aktualizacja
  i rollback, podtrzymanie RTC z baterii.
- **tylko symulator, w obrazach wydania wyłączone:** Modbus RTU (RS485).
- **not implemented:** przepływomierz (od 0.7.0-rc.1 odczyt, bez alarmów), alarmy ciśnienia, microSD, mDNS, TLS, role w panelu sterownika, podpis obrazów.

| Obszar (REQUIREMENTS) | Stan | Dowód |
|---|---|---|
| Silnik: jeden właściciel stanu, kolejka + priorytetowy STOP, tryby disarmed/auto/manual/service/fault, zatrzask awarii, potwierdzanie alarmów | host-tested, compiled | `test_engine.cpp`, `test_controller.cpp` (także TSan) |
| SafeOutputs: jedna sekcja naraz, break-before-make, twardy limit ON (supervisor), UNKNOWN blokuje starty, readback | host-tested, compiled | `test_safe_outputs.cpp`, `test_controller.cpp` |
| Sekcje: start ręczny z czasem, stop, odliczanie, `request_id`, duplikaty nie przedłużają, przerwa między sekcjami, master valve | host-tested, symulator, compiled | `test_controller.cpp`, `test_api.cpp` |
| Programy: kroki, dni tygodnia, wiele godzin, korekta %, kolejka, deduplikacja, następny start | host-tested, symulator, compiled | `test_scheduler.cpp` |
| Czas: Europe/Warsaw (POSIX TZ), DST w obie strony, brak catch-up, skoki czasu, nieważny czas → brak startów | host-tested | `test_tz_crypto.cpp`, `test_scheduler.cpp` |
| SNTP → zegar ważny, zapis do RTC PCF85063, RTC → czas przy starcie | compiled | `net.cpp`, `board.cpp` |
| HAL: TCA9554 (bezpieczna sekwencja init, re-init po POR, readback), DI GPIO4–11, symulacja 8–32 wyjść | compiled / symulator | `drivers.cpp`, `simulator --outputs 32` |
| Wejścia: NO/NC, debounce, czujnik deszczu (P1), przycisk STOP (P1) | host-tested, compiled | `test_controller.cpp`, `test_scheduler.cpp` |
| Konfiguracja: walidacja atomowa, revision, zapis A/B z CRC, odzysk, eksport/import bez sekretów, reset z potwierdzeniem | host-tested, symulator, compiled | `test_config.cpp`, `test_storage.cpp`, `test_api.cpp` |
| Uwierzytelnianie: kod setup z konsoli, PBKDF2, sesje Bearer, backoff, zmiana hasła | host-tested, symulator, compiled | `test_api.cpp` |
| REST API v1 (docs/API.md), limity, rate limit, nagłówki bezpieczeństwa | host-tested, symulator, compiled | `test_api.cpp`, curl |
| Panel WWW PL/EN (pulpit, sekcje, programy, historia, konfiguracja, system/diagnostyka, STOP) | symulator (Playwright 1280 px i 390 px), compiled (gzip w obrazie) | `web/` |
| MQTT + HA Discovery, LWT, odrzucanie retained/dup/okna/stale, brak `switch` | host-tested, E2E z brokerem amqtt w symulatorze, compiled (esp-mqtt) | `test_mqtt.cpp`, `tests/integration/test_mqtt_sim.py` |
| Ethernet W5500 (DHCP/statyczny, hostname), HTTP server na urządzeniu | compiled | `eth.cpp`, `net.cpp` |
| Historia: RAM + trwała w partycji `history` (P1), stronicowanie | host-tested, symulator (restart), compiled | `test_history.cpp` |
| Commissioning: REPL, `relay_pulse`, `reset_test`, `di`, `rtc`, `eth`, `i2c_scan` | compiled | `commissioning.cpp` |
| Bezpieczny start: wyjścia OFF przed wszystkim, zawsze rozbrojony, brak wznowienia cyklu | host-tested (rdzeń), compiled (płytka) | `test_controller.cpp` „boot: …” |
| Modbus RTU master + sterownik Waveshare Modbus RTU Relay (V3) | host-tested, symulator (`--modbus`) | `test_modbus.cpp` |
| Asynchroniczny Modbus (`ModbusWorker`, zadanie `gc_modbus`, transport UART RS485) | host-tested (także TSan), symulator, compiled (`CONFIG_GC_MODBUS_ENABLE=y`); **na urządzeniu tylko monitor, zapis zablokowany, domyślnie wyłączony** (ADR-023) | `test_modbus_async.cpp`, `tests/integration/test_fault_sim.py` |
| Deszcz przerywa program z harmonogramu (ADR-053) | host-tested (także ASan/TSan), symulator, compiled; na płytce HIL-35 pass (punkt 3 w skróconym zakresie) | `test_rain_interrupt.cpp` |
| RS485: magistrala tylko do odczytu, wyszukiwanie, moduł Waveshare Analog Input 8CH, zakładka w panelu (ADR-052) | host-tested (także ASan/TSan), symulator, compiled; na płytce moduł wykryty, **HIL-34 w toku** | `test_rs485.cpp` |
| Czujnik ciśnienia 4–20 mA: bary, przerwa w obwodzie, korekta zera, pulpit (ADR-054) | host-tested (także ASan/TSan), symulator, compiled; na płytce zgodny z manometrem w jednym punkcie, HIL-36 zamknięty w tym zakresie | `test_sensors.cpp` |
| Dowolny czujnik liniowy 4–20 mA: skala, wygładzanie, alarmy, MQTT/HA, edycja w panelu i serwerze (ADR-057) | host-tested (także ASan/TSan), symulator (E2E MQTT i serwera), compiled; na płytce większość punktów pass, **HIL-37 w toku** | `test_sensors_v1.cpp`, `test_sensors_linear.cpp`, `test_sensors_sim.py` |
| Przepływomierz impulsowy: Hz, l/min, suma, kalibracja, MQTT/HA (ADR-063) | host-tested, symulator (także E2E MQTT), compiled; **na płytce: odczyt przy dmuchaniu, podlewanie i suma po restarcie w porządku; HIL-40 w toku, z wodą niesprawdzony** | `test_flow.cpp` |
| Alarmy przepływu, litry na sekcję, microSD, mDNS, TLS, role | not implemented | — |
| OTA przez WWW (ADR-032), Wi-Fi (ADR-033) | zrobione w 0.4.0, hardware-validated | HIL-26, HIL-27, HIL-33 |
| Protokół `proto` 1 w firmware: `meta`, `event`, `boot_id`, `cmd_result` z `request_id` dla STOP, tryb JSON, tokeny API | host-tested (120 testów, także ASan/TSan), symulator (E2E MQTT, test serwera), compiled (0.3.0-dev) | `test_mqtt.cpp`, `test_api.cpp`, `test_mqtt_sim.py` |
| GardenControl Server: rejestr i wykrywanie sterowników, dostępność, polecenia z potwierdzeniami, synchronizacja konfiguracji/historii/alarmów, konflikty | host-tested (pytest 32), symulator (E2E + awarie), Docker (profil `sim`) | `server/backend/tests`, `test_server_sim.py` |
| Serwer: użytkownicy i role, CSRF, kopie, rejestr firmware, statystyki/koszty, kalendarz, pogoda (wyłączona), webhook | host-tested | `server/backend/tests` |
| Serwer: UI (pulpit, sterowniki, konfiguracja, historia, statystyki, kalendarz, mapa, alarmy, ustawienia), PWA | typecheck + build, ręcznie Playwright z 2 symulatorami | `server/frontend` |
| Serwer: Docker Compose, Mosquitto, profil symulatora | obrazy zbudowane i uruchomione (profil `sim`: wykrycie, rejestracja, polecenia, UI; profil `mqtt`: logowanie hasłem, odmowa anonimowych) | `compose.yaml` |
| Serwer: nakładka Traefik | tylko `docker compose config` (na hoście nie działa Traefik) | `compose.traefik.yaml` |
| Serwer: OTA sterowników (ADR-034) | zrobione w 0.4.0, sprawdzone na płytce | HIL-26, HIL-33 |
| Serwer: ciśnienie na żywo, historia co minutę z pracującą sekcją, wykresy (ADR-055) | host-tested (pytest, vitest), E2E z symulatorem; z prawdziwym sterownikiem pierwsze odczyty zapisane 2026-12-19 | `test_sensors.py`, `pressure.test.ts`, `test_server_sim.py` |
| Serwer: przepływomierz | not implemented (etap 2, ADR-063) | — |

## Wyniki testów — 0.2.0 (2026-12-10, rzeczywiste przebiegi)
Szczegóły i tabele: [`AUDIT_REPORT.md`](AUDIT_REPORT.md), rozdz. 5–6.
- `scripts/test.sh` na `c9053cc`: `gc_tests` **111/111** w trzech wariantach (Debug, ASan+UBSan, TSan), `node --check` OK, E2E MQTT **PASS**. Po dodaniu testu FSIM-1 (`87ffc1a`, `493ea46`): **112/112** (Debug).
- Symulacje awarii `tests/integration/test_fault_sim.py` (`87ffc1a`): **22/22 PASS** — moduł RS485 offline w trakcie podlewania (STOP 0–1 ms, wyjście zdalne UNKNOWN, FAULT, po powrocie magistrali OFF), błędy CRC (start odrzucony `output_unavailable`, zawór główny zamknięty), moduł bez przełączenia (FAULT), awaria odczytu I2C w trakcie podlewania (FAULT ≈ 3 s), restart w trakcie podlewania (rozbrojony, wyjścia OFF).
- Panel WWW w symulatorze (Playwright): 1 timer po 6 przełączeniach kart, maks. 1 żądanie w locie, odpytywanie 1 s / 3 s, stabilny przycisk STOP.
- Build `scripts/build.sh --clean` na `f32efde`: sterownik 0xc28f0 B (75% wolne), commissioning 0x6d1f0 B (86% wolne), wariant Modbus 0xc72e0 B (74% wolne); 0 ostrzeżeń; `dist/0.2.0` — `sha256sum -c` 12/12 OK, manifest `git_commit f32efde`, `git_dirty false`.

Wyniki wydania 0.1.0 (commit `ecb88fc`, 83 testy): docs/releases/0.2.0.md w historii Git (commit `1898def`).

## Wyniki testów — 0.3.0-dev (2026-12-11, gałąź `feature/hybrid-server`)
- `scripts/test.sh` (po zmianach `proto` 1): `gc_tests` **120/120** (Debug, ASan+UBSan, TSan), symulacje awarii **22/22 PASS**, E2E MQTT **PASS** (z kontrolą `meta`/`event`/`cmd_result`).
- `scripts/build.sh` na `f0ca748` (drzewo czyste): sterownik 0xc4390 B (74% wolne), commissioning 0x6d1f0 B (86% wolne), 0 ostrzeżeń; `dist/0.3.0-dev` — `sha256sum -c` 12/12, manifest `git_commit f0ca748`, `git_dirty false`, deskryptor aplikacji `0.3.0-dev`. SHA-256: sterownik `9fcb03f4bfc5ef28fac063b1ad37b1ded8d65fb2c9e5741ed982863c64e55497`, commissioning `ac766804c5e2d45c557ea1b82d049262ef6ba9d060ad7d0140beae3ca108e58e`. `dist/0.2.0` nienaruszony (12/12).
- Panel WWW sterownika: sekcja „Tokeny API” (System) sprawdzona w przeglądarce z symulatorem (utworzenie, lista, odwołanie).
- `server/backend`: pytest **30 passed** (3 przebiegi bez niestabilności).
- `tests/integration/test_server_sim.py` (amqtt + 2 symulatory + serwer na 127.0.0.1): **PASS ×3** — wykrywanie, rejestracja z kontrolą tożsamości, polecenia MQTT/REST z potwierdzeniem, STOP oboma kanałami (0,05 s), zgodność rzeczywistych wiadomości ze schematami, brak retained poleceń, konflikt konfiguracji przy równoczesnej edycji lokalnej, historia i cykle; awarie: broker wyłączony (sterownik kończy podlewanie po 6,1 s bez brokera, polecenia przez REST, uzupełnienie historii po powrocie), serwer wyłączony w trakcie podlewania (sterownik kończy w 5,0 s, historia uzupełniona po restarcie), restart sterownika (nowy `boot_id`, rozbrojony), awaria sterownika (LWT, alarm `device_offline`, starty odrzucane natychmiast).
- UI: `tsc --noEmit` bez błędów, `vite build` OK (główny pakiet 364 KB / 110 KB gzip, ECharts ładowany tylko na stronie statystyk); ręcznie w Playwright z 2 symulatorami: logowanie, pulpit na żywo, STOP z UI, edycja i wysłanie konfiguracji (revision 1 → 2), statystyki z wykresem, widok 390 px w trybie ciemnym.
- Docker (2026-12-11, za zgodą właściciela, rootful Docker 29.9.3 na hoście): `docker compose --profile sim build` — `gardencontrol-server:0.3.0-dev` (212 MB) i `gardencontrol-simulator:0.3.0-dev` (119 MB), bez ostrzeżeń kompilacji. Pierwsze uruchomienie ujawniło 2 błędy niewykrywalne przez `docker compose config`, oba poprawione:
  1. serwer kończył się `IndexError` przy imporcie — szukał `VERSION` o 3 katalogi wyżej, czego w obrazie (`/app/gcserver`) nie ma; teraz `GC_VERSION`, potem najbliższy `VERSION` nad pakietem (test regresji `test_version_lookup_in_image_layout`);
  2. Mosquitto (`sim-mqtt` i `mqtt`) z `cap_drop: ALL` nie mógł wykonać `chown` ani zrzucić uprawnień roota — teraz od startu jako `mosquitto` (uid 1883), plik haseł w wolumenie na `/mosquitto/config` (katalog należący do `mosquitto` w obrazie).
  Po poprawkach: `server` **healthy**, `sim-mqtt` i `simulator` działają; skrypt demo: hasło symulatora, sekcje + MQTT, token API, konto admina serwera, wykrycie przez `meta`, rejestracja (`proto` 1), stan `online` (MQTT i REST up) — wszystko PASS; przez serwer w kontenerze: `arm` (REST), `zone_start` (MQTT), STOP (MQTT+REST, 0,04 s), sterownik rozbrojony po STOP; `/api/health` → `0.3.0-dev`, `mqtt_connected: true`; UI w przeglądarce: logowanie, pulpit na żywo, sterownik `online` z oznaczeniem SYMULATOR. Profil `mqtt`: `mosquitto_passwd` w kontenerze OK, logowanie `gcserver` z hasłem — połączono; anonimowo i złym hasłem — odmowa (`Not authorized`); kontener i wolumeny testowe usunięte. Po poprawkach: pytest **32 passed**, `test_server_sim.py` **PASS**.
- Wcześniej: `pip install -r requirements.lock` w czystym venv + `pip check` OK; `npm ci --ignore-scripts && npm run build` w czystym katalogu OK.

## Polecenia
```bash
scripts/setup-toolchain.sh        # jednorazowo: ESP-IDF v5.5.6 do .toolchain/ (bez sudo)
scripts/setup-dev.sh              # venvy (.venv, .venv-mqtt, .venv-server, .venv-ci), npm ci, narzędzia .tools/bin
scripts/test.sh [--quick] [--only etapy]   # testy hosta (+ASan/UBSan, TSan, JS, awarie, MQTT E2E, serwer, UI); GC_TEST_STRICT=1 jak CI
scripts/lint.sh                   # analiza statyczna (ruff, shellcheck, clang-tidy, actionlint, zizmor, compose)
scripts/security-scan.sh secrets|deps|image <obraz>   # gitleaks, osv-scanner
scripts/build.sh [--clean]        # oba obrazy + dist/<wersja>/ (nie flashuje)
scripts/run-simulator.sh          # symulator: http://127.0.0.1:18080/ (dane: ./sim-data)
scripts/run-simulator.sh --outputs 16 --modbus   # + symulowany moduł Modbus mb1
scripts/mqtt-test-broker.sh       # testowy broker 127.0.0.1:18883
scripts/run-server.sh             # GardenControl Server bez Dockera: http://127.0.0.1:18088/ (docs/SERVER.md)
(cd server/backend && ../../.venv-server/bin/python -m pytest -q)        # testy backendu
.venv-server/bin/python -I tests/integration/test_server_sim.py --sim build-host/simulator/gc_simulator
docker compose config             # walidacja compose (budowa obrazów: docs/SERVER.md)
GC_MQTT_HOST=sim-mqtt GC_MQTT_USERNAME= GC_MQTT_BASE_TOPICS=gardencontrol-sim docker compose --profile sim up -d --build   # demo w Dockerze
docker compose --profile sim down  # zatrzymanie demo (dane zostają w wolumenach gcdata/simdata; -v usuwa je)
```
Dostęp do symulatora z innego komputera: `ssh -L 18080:127.0.0.1:18080 <użytkownik>@<serwer>`, potem http://127.0.0.1:18080/. Kod setup wypisuje symulator na stdout przy pierwszym starcie (pusty `sim-data/`).

## Artefakty
`dist/0.2.0/` (lokalnie, ignorowane przez Git): `controller/` i `commissioning/` (bootloader, partition-table, ota_data_initial, aplikacja `.bin` + `.elf`, `flasher_args.json`, `sdkconfig`), `manifest.json` (adresy z `flasher_args.json`, SHA256, rozmiary, wersja toolchainu, commit), `SHA256SUMS`, `FLASHING.md`, `THIRD_PARTY_NOTICES.md`. Weryfikacja: `cd dist/0.2.0 && sha256sum -c SHA256SUMS`.

## Środowisko (sprawdzone 2026-12-10)
- Debian 13 x86_64, gcc/g++ 14.2.0, Python 3.13.5, Node 24 (tylko `node --check`), ASan/UBSan/TSan.
- `.venv`: cmake 3.31.6, ninja 1.11.1.4. `.venv-mqtt`: amqtt 0.12.2 (lock: `tools/mqtt-test/requirements.lock`).
- ESP-IDF v5.5.6 (`880a203a…`) w `.toolchain/esp-idf`, xtensa-esp-elf esp-14.2.0_20260121 w `.toolchain/espressif`.
- Docker rootful 29.9.3 (Compose v5.7.1): testy firmware i serwera nadal bez Dockera (ADR-015); obrazy serwera zbudowane i uruchomione za zgodą właściciela (2026-12-11) — projekt compose `gardencontrol`, sieć `gardencontrol`, serwer na adresie LAN hosta, port 8088 (przez `.env`, od 2026-12-11), panel symulatora tylko na `127.0.0.1:18080`, etykieta `traefik.enable=false`. Port 8080 zajęty na hoście → symulator 18080, serwer deweloperski 18088.
- `.venv-server`: zależności z `server/backend/requirements.lock` (FastAPI 0.167, uvicorn 0.56, aiomqtt 2.5.1, httpx 0.29, pytest 9.2). Node 24.21 / npm 11.19; UI: `server/frontend/package-lock.json` (47 pakietów, `ignore-scripts`).

## Ryzyka i ograniczenia (otwarte)
Punkty 1, 4, 5, 8 i 10 powstały przed testami na płytce; wyniki pomiarów: [`HARDWARE_VALIDATION.md`](HARDWARE_VALIDATION.md), rozdz. 4.

Pełna lista z priorytetami: [`AUDIT_REPORT.md`](AUDIT_REPORT.md), rozdz. 7. Najważniejsze:
1. **TCA9554 nie ma linii reset (HW-1)**: przekaźnik może pozostać ON podczas resetu MCU/bootloadera (przy panic/WDT także na czas zapisu core dump) aż do `board_early_init()`. Nieusuwalne programowo — HIL-03/04/05 (`restart_raw`, EN, panic, wdt) + niezależne odcięcie wody (zawór główny NC / wyłącznik 24 VAC).
2. Odczyt rejestru ekspandera ≠ stan styków; sklejony styk jest niewykrywalny bez czujnika przepływu.
3. Pinout z wiki/ESPHome/kodu producenta; brak schematu PCB (S6). W5500 RST=GPIO39 tylko z kodu demo.
4. Kasowanie flash (historia, NVS) może opóźnić STOP — pomiar HIL-16; priorytet silnika 16 do potwierdzenia pomiarem (HIL-12).
5. Szczyty sterty przy maksymalnych żądaniach oszacowane, nie zmierzone (MEM-2) — `alloc_failures` i `heap_min_free` w HIL.
6. HTTP i MQTT bez TLS — tylko zaufana sieć/VLAN; host w LAN może wywołać backoff logowania (API-3).
7. Modbus: przekaźniki modułu mogą pozostać ON po utracie magistrali lub zasilania (brak watchdoga, bistabilne w wariancie C). Zapis zablokowany w kodzie; odblokowanie dopiero po HIL-13 (echo, adres 0x4000, timeouty, odpięcie A/B) i nowym ADR.
8. RTC: CAP_SEL 12,5 pF przyjęty bez schematu (HIL-11); czas ustawiony fabrycznym firmware jest odrzucany do pierwszej synchronizacji SNTP.
9. ESP-IDF: `condition_variable::wait_for` liczy czas zegarem ściennym (RACE-3) — mało prawdopodobne wydłużenie oczekiwania silnika przy skoku SNTP wstecz.
10. Symulator i testowy broker: wyłącznie loopback; test MQTT z urządzeniem wymaga brokera osiągalnego w LAN — osobna decyzja użytkownika (HIL-18).

### Ryzyka architektury hybrydowej (0.3.0-dev)
11. Token API sterownika w bazie serwera = polecenia (w tym uzbrojenie i start) oraz edycja sekcji i programów; od sesji 6 bez zmian wejść STOP/deszczu, zaworu głównego, limitów, sieci, MQTT i resetu (A-1/A-2) — wolumen `/data` 0700, kopie bez sekretów domyślnie; zmiana hasła sterownika unieważnia tokeny.
12. Polecenia MQTT wymagają zsynchronizowanego czasu serwera i sterownika (okno `ts` ±30 s); start w ciągu 3 s po (re)połączeniu sterownika jest odrzucany — serwer pokazuje to jako odrzucenie, nie ponawia.
13. Strumień `event` jest „best effort”; ciągłość zapewnia REST (`history?since=`) — sterownik bez REST (tylko MQTT) może mieć luki w archiwum serwera.
14. Mosquitto 2.0.23 ostrzega, że podmontowany z hosta plik `acl` nie należy do użytkownika `mosquitto` („przyszłe wersje odmówią”). Przy aktualizacji obrazu Mosquitto trzeba to rozwiązać (np. `chown 1883` pliku na hoście lub kopiowanie ACL do wolumenu); obecna, przypięta wersja działa. Nakładka Traefik nie była testowana z działającym Traefikiem.
15. amqtt 0.12 (broker testowy) nadmiarowo dopasowuje filtr `+/cmd/#` — test filtruje tematy; produkcyjnie zalecany Mosquitto z ACL.

### Ryzyka CI/CD
16. `ci.yml`, `codeql.yml`, `security.yml` i publikacja obrazu działają na GitHubie (`master` zielony); *Release*, *Pages* i *Promote* działają od wydań `v0.3.0-rc.1` i `v0.4.0`.
17. Obraz serwera z `apt-get upgrade` nie jest bit-po-bicie odtwarzalny (zależy od dnia budowy); pochodzenie dokumentują atestacja i SBOM.
18. UI-1 (kosmetyczne, panel sterownika): na karcie programu włączonego i niedziałającego widać pusty znaczek stanu (`web/app.js`, `viewPrograms`). Poprawka zmienia obraz firmware (panel jest wbudowany) — przy następnej zmianie firmware.
19. SA-1 (niskie): `Scheduler::import_fired` parsuje własny zapis `sscanf` bez kontroli przepełnienia (zakres sprawdzany po odczycie) — oznaczone `NOLINT`, do poprawy po HIL. clang-tidy `performance-*` (10 wskazówek: kopie zamiast referencji/`std::move`) — nieblokujące, poza bramką, do przeglądu po HIL.
20. Ustawienia repozytorium (ruleset `master`, środowiska z zatwierdzaniem, Pages ze źródłem „GitHub Actions”, Dependency graph, Dependabot alerts, Private vulnerability reporting) wykonuje właściciel — bez nich publikacja obrazu i wydania nie wymagają dodatkowego zatwierdzenia, a każdy PR ma czerwone `ci-ok` przez *Dependency review* (`docs/CI_CD.md` rozdz. 7). Stan 2026-12-11: zrobione — ruleset `master`, secret scanning, push protection, Dependency graph, Dependabot alerts, Private vulnerability reporting; do zrobienia — środowiska `ghcr`/`release`/`stable-release` z zatwierdzaniem, Pages (źródło *GitHub Actions*, tagi `v*` w `github-pages`), *Workflow permissions* tylko do odczytu (rozdz. 7 pkt 2, 3, 5).

## Pytania do użytkownika (nieblokujące)
- Czy instalacja ma zawór główny NC lub wyłącznik zasilania zaworów sterowany niezależnie? (warunek prób z wodą)
- Jakie napięcie zaworów (24 VAC?) i czy przewidziano tłumiki RC/warystory na stykach?
- Czujnik ciśnienia (odpowiedzi właściciela 2026-12-19): dwuprzewodowy, zasilanie 8–32 V według aukcji, montaż za filtrem,
  a przed zaworem; woda z wodociągu, w przyszłości może też zbiornik na deszczówkę z pompą; „jakiś zawór na pewno będzie”.
  Czy zawór główny będzie elektrozaworem sterowanym przez sterownik i czy przed filtrem? Tylko wtedy odcinek z czujnikiem
  da się sam zamknąć i sprawdzić na wycieki spadkiem ciśnienia. Punkt odniesienia ciśnienia osobny dla każdego źródła
  wody. Moduł 25821: wersja zwykła, „V3” (zdjęcia właściciela, 2026-12-19; `HARDWARE.md`).
- Czy potrzebna jest rola tylko-do-odczytu w panelu sterownika (P1)?

## Następne kroki
Stan 2026-12-31, wydanie stabilne `v0.6.0`, na płytce `0.7.0-rc.1` (lokalny build `d7d051a`), serwer 0.6.0 na serwerze domowym, otwarty HIL-40:
0. **Przepływomierz:** dokończyć HIL-40 (punkty 1, 2, 5 i 7; [HARDWARE_VALIDATION.md](HARDWARE_VALIDATION.md), rozdz. 5). Po montażu w rurze kalibracja, potem etap 2
   (ADR-063): alarmy, litry na sekcję, serwer, OLED.
1. **Przy docelowej instalacji, próby niewykonane na płytce (ADR-062):** odłączenie przewodu magistrali RS485 i przewodu czujnika, zanik zasilania
   modułu, STOP w trakcie wyszukiwania, drugi moduł, czujnik innej wielkości, porównanie z manometrem przy innym ciśnieniu niż 1,6 bar. Potem
   **wnioski z ciśnienia**, gdy będą dane z prawdziwej instalacji: progi alarmów, wykrywanie wycieków i zabrudzenia filtra.
2. **Zależności na następny tydzień:** PR-y Dependabota #70–#73 połączone w serwerze 0.6.1-rc.1, #74 (akcje GitHub) osobno; po zgodzie właściciela.
3. Teksty panelu: „Po zaniku zasilania” wspomina o restarcie z panelu, którego nie ma (ADR-050); liczba kroków programu bez odmiany
   („6 kroki”, `web/i18n.js`, `prog.steps`).
4. Obserwacja `internal_min_free` przy dłuższej pracy 0.5.0 (86 636 B po pierwszym programie, 2026-12-19) i 0.6.0 (77 916 B w rc.1, 71 120 B w rc.3, 69 628 B w rc.5 po 20 min,
   66 780 B po 14 h 16 min). W rc.7 po 21 h 43 min 69 468 B (2026-12-22): nie widać powolnego
   wycieku. W rc.11 z wyświetlaczem 57 416 B po 25 min (`internal_free` 138 759 B)
   i 51 644 B po 15 h 47 min (135 199 B). Po 25 h 27 min nadal 51 644 B (134 651 B, 2026-12-23): nie widać wycieku.
   W 0.6.0 45 836 B już po 9 min (136 959 B, 2026-12-27), najniżej w wersjach 0.6.0, przyczyna nieustalona.
   Po 21 h 34 min nadal 45 836 B (134 655 B): jednorazowy dołek po starcie, nie widać wycieku.
5. **Próba z wodą:** dopiero po niezależnym odcięciu zasilania zaworów (ADR-031) i sprawdzeniu instalacji, jedna sekcja
   pod nadzorem.
6. **Wyświetlacz OLED (ADR-061):** działa na płytce z 0.6.0-rc.11 (2026-12-22). HIL-39 zamknięty decyzją właściciela 2026-12-23
   po dobie pracy (25 h 27 min); zwarć SDA/SCL (punkt 6) nie wykonano. Do rozważenia: licznik błędów wyświetlacza w diagnostyce.

Backlog: przepływomierz, etap 2 (pomiar wody zamiast wydatku nominalnego, przepływ przy zamkniętych zaworach jako znak
wycieku; ADR-063), zawieszenie harmonogramu do daty
i opóźnienie po deszczu, widok liczników i szybki test w serwerze, test nakładki Traefik w docelowym środowisku, A-6, A-8,
A-9, B-11, C-4 z [`AUDIT_0.3.0-dev.md`](AUDIT_0.3.0-dev.md), otwarte ustalenia niskie z
[`AUDIT_REPORT.md`](AUDIT_REPORT.md) (SCHED-4, ARCH-11, PERF-6, MEM-5/6/7, RACE-3), migracja firmware do `firmware/`
(ADR-026).

## Domknięcie wydania 0.2.0 (2026-12-11) — zakończone
1. `scripts/test.sh` na `0a7705a`: `gc_tests` 112/112 (Debug, ASan+UBSan, TSan), `node --check` OK, symulacje awarii 22/22 PASS, E2E MQTT PASS.
2. Kontrolna przebudowa `scripts/build.sh --clean` na `0a7705a`: 10/10 plików `.bin`/`.elf` bajtowo identycznych z `dist/0.2.0`, 0 ostrzeżeń; oryginalny `dist/0.2.0` zachowany (`sha256sum -c` 12/12).
3. `docs/releases/0.2.0.md` dla 0.2.0, [`AUDIT_REPORT.md`](AUDIT_REPORT.md) w wersji końcowej.
4. Tag `v0.2.0` — wersja do testów sprzętowych; wypchnięty do `origin` za zgodą właściciela (2026-12-11) razem z `master` i gałęzią `feature/hybrid-server`.

## Sesja 10 — pierwsza sesja stołowa na płytce (2026-12-12, gałąź `feature/hil-bench-1`)
- Płytka dostarczona. Podłączona przez USB do komputera właściciela z Windows 11, nie do serwera z repozytorium.
  Polecenia wykonuje właściciel, wyniki wkleja do sesji. Zasilanie tylko z USB-C, bez obciążeń.
- Przed startem sprawdzone na serwerze: `sha256sum -c` w `dist/0.2.0` i `dist/0.3.0-dev` (wszystko OK), adresy
  w poleceniach zgodne z `partitions.csv`, esptool w toolchainie 4.14.0, esp-idf-monitor 1.11.0.
- Wykonane (szczegóły i cytaty z logów: [`HARDWARE_VALIDATION.md`](HARDWARE_VALIDATION.md), rozdz. 5):
  - HIL-01 częściowo: ESP32-S3 rev v0.2, PSRAM 8 MB w obudowie, flash 16 MB, Secure Boot i Flash Encryption
    wyłączone. **Napis na PCB „ESP32-S3-POE-ETH-8DI-8RO”** (zamówiony wariant bez PoE) — do wyjaśnienia.
  - HIL-02: kopia fabrycznej flash, 2 zgodne odczyty, SHA-256 `e237d550…c988`, u właściciela.
  - Commissioning 0.2.0 wgrany i uruchomiony: `info`, `i2c_scan`, `relays`, `di`, `rtc`, `eth` odpowiadają.
    Na I2C dodatkowo nieznane urządzenie `0x53`.
- Problem i poprawka instrukcji: `miniterm` na Windows kończy się błędem `ClearCommError` po każdym resecie
  (wbudowane USB odłącza się przy resecie układu). [`FIRST_FLASH.md`](FIRST_FLASH.md) zaleca teraz esp-idf-monitor
  1.11.0, który łączy się ponownie sam, i ma kroki dla Windows 11 (PowerShell, `"16MB"` w cudzysłowie, podwójny odczyt kopii).
- 2026-12-13: moduł PoE niewlutowany, więc to wariant bez PoE. HIL-08 logicznie zgodny (K1–K8 = bity P0–P7, aktywny
  stan wysoki), bez zgłoszonej obserwacji styków. HIL-10: link down/up i ponowny DHCP działają. HIL-11: zapis
  i odczyt RTC działają, baterii brak.
- Kolejne kroki: obserwacja styków K1–K8 (HIL-03/08); test zaniku zasilania bez baterii (RTC ma być INVALID);
  oznaczenie modułu, urządzenie 0x53; potem HIL-04/05 (przekaźnik przez reset) z miernikiem.
- 2026-12-13, ciąg dalszy:
  - **HIL-04 nie przeszedł.** Przekaźnik zostaje załączony w trybie pobierania i wyłącza się dopiero po normalnym
    starcie. Zasady dopisane do SAFETY.md: obowiązkowe niezależne odcięcie zasilania zaworów, a przed wgrywaniem
    firmware STOP i odcięcie zasilania.
  - Zaliczone: HIL-05 (wyłączenie po resecie, pomiar stoperem), HIL-08, HIL-19, HIL-20.
  - W większości sprawdzone: HIL-09 (DI1–DI8), HIL-17 (panel, konfiguracja, restart, sekcja, STOP 3 ms bez
    obciążenia), HIL-18 (produkcyjny broker z HA, decyzja właściciela: discovery, sterowanie, LWT, ponowne łączenie).
  - Backlog z sesji:
    - `last_stop_latency_ms` = 0 jest niejednoznaczne;
    - brak zdarzenia „sekcja przerwana restartem”;
    - brak informacji w HA o odrzuconym poleceniu;
    - `eth` w commissioning pokazuje IP przy braku linku.
- 2026-12-13, ciąg dalszy, część 2:
  - HIL-15 zaliczony na commissioning 0.3.0-dev.
  - HIL-24: dioda przyjmuje kolejność RGB, więc domyślne `CONFIG_GC_LED_ORDER_GRB=n`.
  - HIL-25: najlepszy ton 4000 Hz, więc domyślne `CONFIG_GC_BUZZER_FREQ_HZ=4000`. Commit `14eadf8`.
  - Testy hosta `--only unit,fault,mqtt` PASS.
  - `scripts/build.sh --clean`: 0 ostrzeżeń, nowe `dist/0.3.0-dev` z `14eadf8`, sterownik `5f553e3c…`,
    commissioning `e851e103…`. Poprzednie `dist/0.3.0-dev` (z `f87eab9`) skopiowane do katalogu tymczasowego sesji.
  - **Decyzja właściciela: na płytce zostaje 0.3.0-dev** (sterownik), zamiast 0.2.0. Testy HIL od teraz na
    0.3.0-dev, w tym HIL-21…25. Powrót do 0.2.0 może wymagać resetu konfiguracji, bo 0.3.0 zapisuje nowe sekcje.
- 2026-12-13, ciąg dalszy, część 3:
  - HIL-21: tokeny, w tym odrzucenie zmiany `inputs` tokenem → `403 session_required`.
  - HIL-24 i HIL-25: stany diody i STOP w sterowniku.
  - HIL-12 zaliczony programowo: STOP 6 ms przy około 66 zapytaniach/s, 0 błędów, `heap_min_free` 143 KB.
  - HIL-22, etap REST, zaliczony: serwer w LAN steruje płytką, sterownik działa przy zatrzymanym serwerze.
  - **Decyzja właściciela: MQTT serwer ↔ sterownik (reszta HIL-22) i HIL-23 pominięte na razie.** Serwer
    zostaje na brokerze symulatora, sterownik na brokerze produkcyjnym.
  - Serwer w LAN ma zarejestrowany sterownik `gc-3ac4e3` (REST, token `gcserver`).
- Następna sesja:
  - HIL-16;
  - token jawnie w NVS (odczyt partycji);
  - HIL-06, HIL-07, HIL-13, HIL-14 według dostępnego sprzętu;
  - bateria RTC, zdjęcie płytki (`0x53`), niezależne odcięcie zasilania zaworów;
  - decyzja o HIL-04 jako opisanym ograniczeniu sprzętu;
  - wydanie 0.3.0 (pre-release) po wypchnięciu gałęzi `feature/hil-bench-1`.
- 2026-12-13, zakończenie sesji 10:
  - HIL-07 (częściowo, polecenie `i2c_fault` w commissioning, commit `f08bd23`) i HIL-14 zaliczony.
  - PR #12 scalony do `master` (`a2b7af0`) za zgodą właściciela. CI, CodeQL i Security na `master` zielone.
    Obraz serwera nie był publikowany ponownie (serwer bez zmian).
  - Dokumentacja zsynchronizowana z wynikami (README, HARDWARE, FIRST_FLASH, ROADMAP, TESTING, DECISIONS ADR-031,
    PROMPT_HARDWARE).
- Backlog z sesji 10:
  - `last_stop_latency_ms: 0` niejednoznaczne;
  - brak zdarzenia „sekcja przerwana restartem”;
  - brak informacji w HA o odrzuconym poleceniu;
  - `eth` w commissioning pokazuje IP bez linku;
  - nazwa i opis `mqtt.publish_failures` (ponowienia, nie utrata);
  - test łączny HTTP + burza zdarzeń + MQTT i limit outboxu (`heap_min_free` 94 KB);
  - start MQTT dopiero po uzyskaniu IP.
- 2026-12-13, wydanie **v0.3.0-rc.1** (za zgodą właściciela):
  - PR #14 (`VERSION`, `CHANGELOG`, joby `pages` warunkowe przez zmienną `GC_PAGES`) scalony jako `4087793`,
    tag `v0.3.0-rc.1` na tym commicie.
  - `release.yml` (run 49055307314): testy, firmware, paczki, obraz `ghcr.io/bgga/gardencontrol-server:0.3.0-rc.1`
    i pre-release (6 zasobów) przeszły. Job strony instalatora nie przeszedł: `collect_releases.sh` bez bitu
    wykonywania. Poprawka w PR #15 (`1e2adbd`).
  - `pages.yml` uruchomiony ręcznie (run 49056508515): sukces. https://bgga.github.io/GardenControl/ udostępnia
    0.3.0-rc.1 (commissioning i sterownik, `UNVERIFIED_HARDWARE`). Wersji 0.2.0 tam nie ma, bo nie ma wydania GitHub.
  - Pages włączone przez właściciela: źródło GitHub Actions, `GC_PAGES=true`, w środowisku `github-pages` reguły
    `master` i tag `v*`.

## Sesja 11 — aktualizacja firmware przez panel (OTA), 0.4.0-dev (2026-12-13, gałąź `feature/ota`)
- Prośba właściciela: Wi-Fi i OTA. Decyzje: OTA najpierw; **bez podpisu obrazu** („tylko integralność”); antena jest;
  PSRAM włączony razem z Wi-Fi (następny krok). `VERSION` → `0.4.0-dev`.
- Zakres OTA (ADR-032):
  - `gc_core`: `ota.hpp/.cpp` (skaner typu obrazu, decyzja kontroli zdrowia), blokada konserwacji w kontrolerze
    (`CmdType::SetMaintenance`, `Err::MustDisarm`, `Err::Maintenance`), `ApiRouter::ota_upload` (strumieniowo).
  - Firmware: `EspOtaWriter` (zapis sekwencyjny, `esp_ota_end`, nazwa projektu), dedykowany handler HTTP, restart
    po 2 s, próba po restarcie w zadaniu serwisowym, diagnostyka `ota`, znaczniki obrazu w sterowniku i commissioning.
  - Symulator: symulowany zapis (nagłówek ESP i deskryptor aplikacji), bez restartu.
  - Panel: karta „Aktualizacja firmware” (XHR z postępem, opcjonalny SHA-256, oczekiwanie na nowy `boot_id`).
  - Dokumentacja: API.md („Aktualizacja firmware”), SAFETY, DECISIONS (ADR-032), REQUIREMENTS, ROADMAP, TESTING,
    README, CHANGELOG, HARDWARE_VALIDATION (HIL-26, bramka od 0.4.0).
- Sprawdzone na serwerze:
  - znaczniki w prawdziwych obrazach: sterownik zawiera tylko `controller`, commissioning tylko `commissioning`;
  - symulator przez REST na obrazach z `dist/`: obraz sterownika 0.4.0-dev z SHA-256 → 200; commissioning →
    `ota_wrong_image`; obraz 0.3.0-rc.1 bez znacznika → `ota_not_gardencontrol`; zła suma → `ota_sha256_mismatch`;
    uzbrojony → odrzucone; blokada zwalniana po każdym błędzie (zdarzenia w historii).
- Weryfikacja (`gc-verify`): testy hosta ALL PASS (`gc_tests` 143/143 ×3 Debug, ASan+UBSan, TSan; symulacje awarii,
  E2E MQTT, pytest 57, E2E serwera, vitest 17), lint PASS (po poprawce dwóch ustaleń clang-tidy), build ESP32-S3
  0 ostrzeżeń: sterownik 847 776 B (0.3.0: około 0,8 MB), commissioning 470 592 B.
- **Niezweryfikowane na płytce:** zapis do slotu, próba i rollback, czas wysyłania, zachowanie przekaźników przy
  restarcie po aktualizacji — HIL-26.
- Backlog od właściciela (2026-12-13): **poprawić UI panelu sterownika (`web/`)** — niektóre ramki (karty) rozjeżdżają
  się. **Zrobione w sesji 12** (gałąź `fix/panel-layout-alarm-ack`).

### Sesja 11, część 2 — Wi-Fi i PSRAM (gałąź `feature/ota`)
- Zakres (ADR-033): `network.mode`/`wifi_ssid` z walidacją, `POST secrets/wifi`, `gcp/wifi.cpp` (STA, WPA2/WPA3,
  ponowne łączenie), start łączy według trybu w `net.cpp`, pierwszeństwo trasy Ethernetu, diagnostyka `network.wifi`
  i `memory.psram`, PSRAM w `sdkconfig.defaults`, commissioning `wifi_scan`, panel (karta sieci), symulator (sekret,
  bez radia), HIL-27 (wymagany od 0.4.0), dokumentacja (API, ADR-033, ADR-016, HARDWARE, FIRST_FLASH, REQUIREMENTS,
  TESTING, README, CHANGELOG).
- Symulator przez REST: hasło Wi-Fi przyjęte, w konfiguracji tylko `wifi_password_set: true`; tryb `both` z SSID
  zapisany; tryb `wifi` bez SSID → `422 network.wifi_ssid: required`.
- Build (`scripts/build.sh --clean`, 0 ostrzeżeń): sterownik 1 195 280 B (62 % slotu wolne), commissioning 880 736 B;
  statycznie DIRAM 39,4 %.
- Weryfikacja (`gc-verify`, 2026-12-13): ALL CHECKS PASSED — `gc_tests` 147/147 ×3 (Debug, ASan+UBSan, TSan), symulacje
  awarii, E2E MQTT, pytest, E2E serwera, vitest, lint, build UI serwera, firmware 0 ostrzeżeń.
- **Niezweryfikowane na płytce:** PSRAM octal przy starcie, Wi-Fi z anteną, ponowne łączenie, tryb `both`, zużycie
  pamięci i brownout przy nadawaniu — HIL-27.
- Decyzja właściciela (2026-12-13): aktualizacje OTA mają być też wysyłane z GardenControl Server — przez **uprawnienie
  przy tokenie** (domyślnie wyłączone, nadawane w panelu lokalnym), bez podpisu, tylko obrazy z wydań GitHub. Zrobione
  w części 3 (bez sprawdzania atestacji — patrz niżej).

### Sesja 11, część 3 — aktualizacja firmware z GardenControl Server (ADR-034, gałąź `feature/ota`)
- Firmware: flaga `firmware` przy tokenie API (tylko przy tworzeniu, w sesji hasła; zapis `t2`, tokeny bez flagi dalej
  `t1` dla zgodności z 0.3.x), `POST ota` przyjmuje sesję albo token z flagą, `caps` `ota_v1` w `GET info`, `detail`
  zdarzenia `ota_started` (`session`/`api_token`). Panel: pole wyboru przy tworzeniu tokenu z ostrzeżeniem.
- Serwer: migracja bazy 2 (`source`, `release_tag`, `verified`, `kind`), `POST /api/firmware/import` (pobranie z wydania
  `GC_RELEASES_REPO`, zgodność z `SHA256SUMS`, wersją z tagu i znacznikiem obrazu sterownika), `POST
  /api/devices/{id}/firmware` (tylko zweryfikowane obrazy; sprawdza `ota_v1`, rozbrojenie, bezczynność; zadanie w tle,
  `X-Image-SHA256`), `jobs` w `GET /api/firmware`, audyt. UI: Ustawienia → Firmware (import po tagu, wybór obrazu
  i wysyłka przy sterowniku, stan zadania), komunikaty błędów PL/EN.
- Sprawdzone na symulatorze klientem REST serwera z obrazem `0.4.0-dev` z builda: token bez flagi → `403
  session_required`, token z flagą → `200`, zła suma → `422 ota_sha256_mismatch`.
- Przegląd UI (izolowane demo, 1280 i 390 px, bez błędów konsoli i bez przewijania w poziomie): Ustawienia → Firmware
  (import, lista z oznaczeniem zweryfikowany/niezweryfikowany, wysyłka), odmowa przy podlewaniu (`device_not_idle`),
  token demo bez uprawnienia → błąd zadania `firmware_permission_missing` z instrukcją; panel sterownika: karta tokenów
  z polem uprawnienia. Poprawione: szerokość wyboru obrazu i zawijanie wersji na telefonie.
- Zadanie wysyłki kończy się stanem `failed` także przy nieoczekiwanym wyjątku (`internal_error`), żeby nie blokować
  kolejnych prób.
- Weryfikacja (`gc-verify`, 2026-12-13): ALL CHECKS PASSED — `gc_tests` 148/148 ×3 (Debug, ASan+UBSan, TSan), symulacje
  awarii, E2E MQTT, pytest 62, E2E serwera, vitest 17, lint, build UI serwera (CSP OK), firmware 0 ostrzeżeń.
- PR #17: CodeQL zgłosił 2 × partial SSRF (tag z żądania w adresie pobierania) i 1 × log injection (ID sterownika).
  Poprawka: tag jest teraz walidowany przez `fullmatch` (`vX.Y.Z` albo `vX.Y.Z-alpha|beta|rc.N`, bez zer wiodących,
  tylko cyfry ASCII) i składany od nowa z liczb i stałych etykiet. Stare `$` przepuszczało tag zakończony nową linią.
  ID sterownika w logu jest pozbawione znaków końca linii. Po poprawce: pytest 63 (nowy test odrzucanych tagów),
  vitest 17.
- **Nie zrobione:** weryfikacja atestacji pochodzenia (Sigstore) na serwerze — wymagałaby dodatkowej zależności;
  ADR-034 zostawia to razem z podpisem obrazów. **Niezweryfikowane na płytce** — HIL-26 punkt 4.

## Sesja 12 — układ panelu sterownika i potwierdzanie alarmów na serwerze (2026-12-13, gałąź `fix/panel-layout-alarm-ack`)

- PR #17 scalony (`ffc8ca8`), CI na `master` zielone, obraz `edge` z atestacją na `ffc8ca8`. Serwer w LAN zaktualizowany
  do 0.4.0-dev (przebudowa z `master`), wcześniej pełna kopia bazy w `backups/` wolumenu danych (`*-pre-0.4.0.sqlite`,
  integrity ok, schemat 1). Migracja do schematu 2 przeszła, liczby rekordów bez zmian.
- **Panel sterownika, zakładka Konfiguracja** (zgłoszenie właściciela: karty nachodzą na siebie, wszystko ściśnięte):
  - karty ułożone bezpośrednio w `<main>` nie miały odstępów — stykały się krawędziami (`main > * + *`);
  - pierwsza siatka 3 + 1 karta z pustymi polami → dwie kolumny (`.grid.two`): Ogólne, Czas, Limity, Zawór główny;
    Sieć i MQTT obok siebie, Sygnalizacja na całą szerokość;
  - pola w siatce mają wspólną linię dolną (etykieta zawijana nie przesuwa pola), jednakowe wysokości pól i list,
    pola wyboru wyrównane do linii pól; na telefonie dwie kolumny krótkich pól zamiast jednej;
  - Sygnalizacja: przełączniki w osobnej grupie, wartości (jasności, cisza nocna) w siatce;
  - kroki programu w jednej linii także na telefonie (przyciski ↑ i × z opisem `aria-label`);
  - przy haśle Wi-Fi przycisk miał napis „Zapisz hasło MQTT” → „Zapisz hasło Wi-Fi”;
  - pasek zakładek na telefonie przewija się do aktywnej zakładki; karta tokenów: odstęp przy polu uprawnienia.
  - Sprawdzone w symulatorze (1280, 900, 390, 320 px; wszystkie zakładki): brak przewijania w poziomie, brak
    stykających się bloków, pola w każdym wierszu siatki wyrównane, brak błędów konsoli.
- **Serwer: alarm sterownika, którego nie da się potwierdzić.** Lista alarmów sterownika jest w RAM; po restarcie
  płytki alarm znika z niej, serwer oznacza go jako ustąpiony, ale niepotwierdzony, więc dalej go pokazuje.
  „Potwierdź” wysyłał komendę do sterownika, który odpowiadał `not_found`. Teraz alarm ustąpiony na sterowniku jest
  potwierdzany na serwerze (audyt `alarm_ack` z dopiskiem `cleared_on_device`), a odpowiedź `not_found` wymusza
  synchronizację stanu. Test: `test_alarm_gone_from_device_is_acknowledged_on_the_server` (bez poprawki nie przechodzi).
- Weryfikacja (`gc-verify`, 2026-12-13): ALL CHECKS PASSED — `gc_tests` 148/148 ×3 (Debug, ASan+UBSan, TSan), symulacje
  awarii, E2E MQTT, pytest 64, E2E serwera, vitest 17, lint, build UI serwera (CSP OK), firmware 0 ostrzeżeń:
  sterownik 1 197 152 B (62% slotu wolne), commissioning 880 736 B.
- **Niezweryfikowane na płytce:** wygląd panelu z prawdziwego urządzenia (te same pliki `web/`, spakowane w obrazie).

- PR #18 scalony (`7bbe727`). Sesja stołowa 2 z 0.4.0-dev (wyniki w `HARDWARE_VALIDATION.md`): HIL-26 zaliczony dla
  aktualizacji z panelu, właściciel zamknął go bez przerwań w trakcie, rollbacku i wysyłki z serwera; HIL-27 częściowo.
  Ustalenie do zbadania: `internal_min_free` około 40 KB po starcie z Ethernetem, Wi-Fi i MQTT naraz.
- Wydanie `v0.4.0-rc.1` (pre-release, decyzja właściciela 2026-12-13): `VERSION` 0.4.0-rc.1, CHANGELOG.
- Aktualizacja z GardenControl Server (`v0.4.0-rc.1`) działa na płytce (właściciel). Decyzje właściciela (ADR-035):
  HIL-04 przyjęte jako ograniczenie, Modbus poza wersją stabilną. `check_hil_report.py`: `ACCEPTED` tylko dla HIL-04,
  HIL-13 niewymagany od 0.4.0 przy obrazach bez Modbus. Sprawdzone na zasobach `v0.4.0-rc.1` raportem testowym
  (poza repozytorium): poprawny → PASS, `ACCEPTED` przy HIL-05 → odmowa.
- Plan sesji 3 (przedstawiony właścicielowi): HIL-18/22 z produkcyjnym brokerem HA (decyzja właściciela), obraz
  testowy z awarią I2C (decyzja właściciela, ADR-036). Gałąź `feature/bench-i2c-fault`: endpoint `bench/i2c_fault`,
  `scripts/build-bench.sh`, blokada w `build.sh` i bramce, panel i odznaka w serwerze, `tests/test_bench.cpp`.


## Sesja 13 — sesja stołowa 3 (2026-12-13, gałąź `docs/hil-bench-3`)

- PR #22 (obraz testowy z awarią I2C, ADR-036) scalony (`39c28e0`), CI na `master` zielone.
- Na płytce, obraz testowy `0.4.0-rc.1-bench`, potem `v0.4.0-rc.1`: zaliczone HIL-01, 03, 07, 09, 10, 17, 21, 23, 25,
  27; HIL-18 zamknięty decyzją właściciela; HIL-24 bez oceny jasności w dzień. Wyniki: `HARDWARE_VALIDATION.md`.
- Wniosek z HIL-07: przy awarii I2C przekaźnik trzyma stan do odzyskania magistrali — potwierdza konieczność
  niezależnego odcięcia zasilania zaworów (ADR-031) przed podłączeniem zaworów.
- Ustalenie z sesji 2 (`internal_min_free` 40 KB) nie powtórzyło się: 109 KB po aktualizacji i przez 36 min
  obciążenia (HIL-23). Zamknięte jako niepowtarzalne; obserwować w kolejnych odczytach.
- `compose.yaml`: przekazanie `GC_REST_POLL_S` do kontenera (wcześniej ignorowane). Serwer w LAN tymczasowo z
  odpytywaniem co 1 s na czas HIL-23 (zgoda właściciela), potem przywrócone 5 s.
- Dalej w tej sesji: HIL-06 zaliczony (praca do 4,5 V, reset `brownout`, start rozbrojony, K1 wyłączony; 24 V
  stabilnie); HIL-24 zaliczony (jasność, obserwacja właściciela); HIL-11 zamknięty decyzją właściciela bez baterii.
- Dołek `internal_min_free` (52 KB po starcie przy 4,5 V, wcześniej 40 KB), `alloc_failures` 0: drzewo cJSON
  strony historii (100 zdarzeń, około 2300 przydziałów, szacunkowo 70–100 KB na ESP32) w wewnętrznej RAM. Poprawka:
  `cJSON_InitHooks` z PSRAM w `controller_app.cpp`. `gc-verify`: wszystkie testy hosta, lint, firmware 0 ostrzeżeń
  (sterownik 1 198 464 B). Potwierdzone na płytce z `0.4.0-rc.2-dev`: po stronach Historii `internal_min_free`
  104 484 B bez zmian, `heap_min_free` −44 KB (PSRAM).
- Pozostało do wersji stabilnej: HIL-22 (`meta`, `event`, `cmd_result` przez MQTT), HIL-26 przypadki przerwań
  i rollbacku (zamknięty decyzją),  wydanie `v0.4.0`, ponowna weryfikacja na obrazach wydania,
  `docs/hil-reports/0.4.0.json`, Promote.
- Prośby właściciela: (1) panel — po „Dodaj sekcję” strona przeskakiwała na górę: `render()` zachowuje teraz pozycję
  przewijania przy ponownym rysowaniu tej samej zakładki (nowa zakładka od góry); sprawdzone w symulatorze
  (Playwright, 390 px: 1024 → 1055 px po dwóch kliknięciach, zmiana zakładki → 0). (2) Pulsacja diody:
  `signals.led_breathe` (domyślnie wyłączona), `Blink::Breathe` dla stanów spokojnych, okres 4 s, 20–100 %,
  nie w ciszy nocnej; zadanie sygnalizacji i tak działa co 20 ms (zapis WS2812 co takt tylko przy pulsacji).
  Test `signals: optional breathing of calm states`; symulator: `blink` `breathe` po włączeniu.
- `VERSION` 0.4.0-rc.2-dev (obraz do testów na płytce, odróżnialny od `v0.4.0-rc.1`).
- `gc-verify`: 151 przypadków ×3, lint, firmware 0 ostrzeżeń (sterownik 1 199 168 B).
- Właściciel: przewijanie w panelu i pulsacja diody działają na płytce. Decyzja: wydanie `v0.4.0` jako pierwsze
  wydanie stabilne. `VERSION` 0.4.0, CHANGELOG `[0.4.0]`. Dalej: tag, obrazy z wydania na płytce (krótka kontrola),
  `docs/hil-reports/0.4.0.json`, Promote.
- PR #23 scalony (`f76d19e`), CI na `master` zielone. Tag `v0.4.0`, workflow Release: pre-release z kompletem zasobów,
  sumy i atestacja OK. Obrazy wydania sprawdzone na płytce (commissioning i sterownik). Raport
  `docs/hil-reports/0.4.0.json`; lokalnie `check_hil_report.py` na pobranych zasobach: PASS. Dalej: PR z raportem,
  workflow „Promote release (after HIL)” z zatwierdzeniem właściciela w środowisku `stable-release`.
- Promote `v0.4.0` zatwierdzony przez właściciela: wydanie stabilne (*Latest*), strona instalatora przebudowana.
  Tytuł i notatki poprawione ręcznie; PR #25 (`promote_notes.py`) robi to automatycznie przy kolejnych wydaniach.
- ADR-037 (decyzja właściciela): `hw_status` `HIL_VALIDATED` + `hil_report` z raportów HIL przy konfiguracji builda
  (`scripts/hil_status.py`, te same reguły co bramka); panel i serwer pokazują zieloną odznakę; serwer czyta status
  także z `GET status`. `gc-verify`: 152 przypadki ×3, pytest 66, vitest 17, lint, UI, firmware 0 ostrzeżeń;
  obraz z `GC_HIL_REPORT="0.4.0"`. Odznaka na płytce do sprawdzenia na obrazach `v0.4.1`.
- `VERSION` 0.4.1, CHANGELOG `[0.4.1]`. Dalej: PR, tag `v0.4.1`, kontrola obrazów na płytce, raport
  `docs/hil-reports/0.4.1.json`, Promote.

## Sesja 14 — przegląd dokumentacji (2026-12-13, gałąź `docs/review-2026-12-13`)

- Prośba właściciela: sprawdzić, czy dokumentacja odpowiada stanowi prac. Poprawione opisy sprzed bramki HIL
  (0.2.0/0.3.0-dev „na płytce”, „UNVERIFIED_HARDWARE dla wszystkich wydań”, „instalator po pierwszym wydaniu”,
  Wi-Fi/OTA/sygnalizacja „niezweryfikowane na płytce”, *Release/Pages/Promote* „nie uruchomione”) w: README,
  `docs/README.md`, STATUS (nagłówek), REQUIREMENTS (P0 zaznaczone z zastrzeżeniem: bez obciążeń, bez testu
  statycznego IP), ROADMAP (H6, H8–H11), SAFETY (wynik HIL-07, zakres sprawdzony na płytce, stan bramek),
  HARDWARE (moduł, W5500 RST, RS485), TESTING (lista HIL), FIRST_FLASH (pliki z wydania 0.4.0, instalator, OTA),
  DEPLOYMENT, SERVER, SECURITY (wspierane wersje), HYBRID_ARCHITECTURE, PROMPT_HARDWARE, HARDWARE_VALIDATION
  (status), `hil-reports/README.md`, CHANGELOG (`[0.4.0]` jako stabilne).
- Instalator: ostrzeżenie mówiło, że firmware nie przeszedł testów na płytce — teraz rozróżnia wydania stabilne
  (HIL bez obciążeń) i pre-release. Na stronie dopiero po udanym wdrożeniu Pages.
- Bez zmian (zapis historyczny): ADR-y, raporty audytów, `releases/0.2.0.md`, wcześniejsze sesje w tym pliku.
- Nie zmieniono: nazwy lokalnego obrazu w `compose.yaml` (`gardencontrol-server:0.3.0-dev` — tylko etykieta
  lokalnego builda, używana przez skrypt przebudowy serwera w LAN).

## Sesja 15 — raport HIL 0.4.1 (2026-12-14, gałąź `docs/hil-report-0.4.1`)

- Właściciel wkleił diagnostykę po nocnej pracy sterownika 0.4.1 i historię zdarzeń (seq 6912–6956). Wnioski:
  brak restartów, błędów I2C, braków pamięci i luk MQTT; test ręczny sekcji 1–8 po 60 s i program 1
  z harmonogramu (06:20, 6 × 100 s) z dokładnością do 50 ms, przerwy 2 s, nigdy dwie sekcje naraz. Szczegóły:
  [`HARDWARE_VALIDATION.md`](HARDWARE_VALIDATION.md), „Kontrola obrazów wydania `v0.4.1`”.
- Zasoby wydania `v0.4.1` pobrane i sprawdzone: `SHA256SUMS`, atestacja paczki firmware, `sdkconfig` bez Modbus
  i wstrzykiwania awarii; `build` `elf:bb91979aa` z diagnostyki = hash ELF w obrazie sterownika z wydania.
- Decyzja właściciela: raport 0.4.1 bez uruchamiania commissioning 0.4.1 (zmiana względem 0.4.0 tylko w tekście
  linii `status:`). Raport `docs/hil-reports/0.4.1.json`; `check_hil_report.py --assets` na pobranych zasobach:
  PASS; `scripts/hil_status.py 0.4.1` → `0.4.1` (kolejne buildy pokażą „HIL 0.4.1”).
- Obserwacja do decyzji właściciela: po każdym restarcie sterownik jest rozbrojony (ADR-013), a RTC nie ma baterii —
  po zaniku zasilania harmonogram nie ruszy bez ręcznego uzbrojenia (i czasu z SNTP). Możliwości: powiadomienie
  w Home Assistant o trybie innym niż `auto`; opcjonalne automatyczne uzbrojenie po zaniku zasilania (zmiana
  polityki bezpieczeństwa: ADR, testy, HIL). Do monitorowania: `internal_free` w kolejnych odczytach diagnostyki.
- PR #28 scalony (`1e7c8b3`), CI na `master` zielone. Właściciel uruchomił Promote: `v0.4.1` stabilne (*Latest*),
  strona instalatora wdrożona (problem z Pages z 2026-12-13 ustąpił).
- Notatki wydania z `promote_notes.py` twierdziły zawsze, że oba obrazy sprawdzono na płytce — dla 0.4.1 nieprawda
  (commissioning). Notatki `v0.4.1` poprawione ręcznie za zgodą właściciela; raport ma teraz opcjonalne pole
  `board_checked_images`, a skrypt pisze tylko to, co z niego wynika (bramka sprawdza format pola).
- Dokumentacja zaktualizowana do 0.4.1 jako wydania stabilnego (README, FIRST_FLASH, SERVER, DEPLOYMENT,
  HARDWARE_VALIDATION, CHANGELOG).
- Pytanie właściciela: podział repozytorium na firmware i serwer. Odpowiedź (bez zmian w repo): CI już uruchamia
  joby według zmienionych ścieżek; sprzężone są tylko wydania (jeden `VERSION` i tag — poprawka serwera zmienia obraz
  firmware i wymaga nowego raportu HIL). Propozycja: jedno repozytorium, osobne ścieżki wydań (własna wersja, tag
  i workflow serwera, bez HIL); dwa repozytoria odradzane (schematy protokołu, testy E2E z symulatorem, dwa PR-y
  przy zmianie protokołu). Decyzja właściciela później — najpierw ADR.

## Sesja 16 — podstrony konfiguracji w panelu sterownika (2026-12-14, gałąź `feat/panel-config-subpages`)

- Zgłoszenie właściciela: przy dwóch programach zakładka Konfiguracja jest bardzo długa i trzeba dużo przewijać.
- Zakładka podzielona na podstrony z drugim rzędem zakładek: Ogólne (ogólne, czas, limity, zawór główny), Sekcje,
  Programy, Wejścia, Sieć i MQTT, Sygnalizacja. Wszystkie podstrony edytują jedną kopię konfiguracji: przycisk
  „Zapisz” wysyła całość, a przejście między podstronami nie gubi niezapisanych zmian. Błędy walidacji zostają
  widoczne na każdej podstronie z odnośnikiem do właściwej; zakładka z błędami pokazuje ich liczbę. Adres
  `#config/<podstrona>` otwiera podstronę; zmiana podstrony nie dodaje wpisu w historii przeglądarki.
- Sprawdzone w symulatorze (Playwright; 8 sekcji, 2 programy): wysokość strony przy 1280 px z 5535 px do
  900–2149 px na podstronę, przy 390 px z 9274 px do 1087–3291 px; brak przewijania w poziomie. Sprawdzone też:
  zmiany zachowane między podstronami; błąd kroku programu zapisany z podstrony Sieć i MQTT → „Programy (1)”
  i odnośnik do podstrony; poprawny zapis z podstrony; „Odrzuć zmiany” czyści błędy; odświeżenie z
  `#config/inputs`; powrót z Pulpitu na ostatnią podstronę; pytanie o niezapisane zmiany przy wyjściu z zakładki.
- Panel jest częścią obrazu firmware: zmiana trafi do kolejnej wersji firmware, która przed wydaniem stabilnym
  potrzebuje raportu HIL.
- Właściciel zlecił wydanie: `VERSION` 0.4.2, sekcja `[0.4.2]` w CHANGELOG, wiersz w tabeli README. Tag `v0.4.2`
  po scaleniu PR z wersją; wydanie jest pre-release (`UNVERIFIED_HARDWARE` w tytule) do raportu HIL 0.4.2 i Promote.
- Właściciel wgrał 0.4.2 przez panel: diagnostyka po 265 s — `fw_version` 0.4.2, `build` `elf:9076ba14d` = obraz
  z wydania, `ota_0` bez `pending_verify` (zatwierdzone), `HIL_VALIDATED` z raportem 0.4.1, `internal_min_free`
  106 KB, zero błędów I2C, historii i alokacji; `outbox_full: 3` to ponowienia przy połączeniu MQTT, bez strat.
- Na prośbę właściciela zakładka System też ma podstrony (gałąź `feat/panel-system-subpages`): Ogólne (język,
  hasło), Tokeny API, Aktualizacja firmware, Diagnostyka. Wspólny mechanizm z Konfiguracją (`SUBPAGES`,
  `subTabs`). Budowana jest tylko bieżąca podstrona, więc tokeny i diagnostyka nie są pobierane bez potrzeby.
  Symulator (Playwright): wysokość z 2198 px (1280) i 2800 px (390) do 800–1238 i 844–1473 px; przy przełączaniu
  podstron zapytania tylko `GET auth/tokens` (Tokeny) i `GET diagnostics` (Diagnostyka); utworzenie tokenu,
  `#system/ota` po odświeżeniu, powrót z Konfiguracji na ostatnią podstronę obu zakładek; brak błędów w konsoli.
- CodeQL w PR #32 (`js/remote-property-injection`): nazwa zakładki z adresu była kluczem obiektu, więc `#constructor/x`
  lub `#__proto__/x` zatrzymywały skrypt panelu przy starcie (sprawdzone w symulatorze: bez formularza logowania).
  Poprawka: klucze tylko z `SUBPAGES`; po niej oba adresy otwierają Pulpit, `#system/diag` i `#config/zones` działają.
- Właściciel zlecił pre-release z podstronami zakładki System: `VERSION` 0.4.3, sekcja `[0.4.3]` w CHANGELOG,
  wiersz w tabeli README (0.4.2 zastąpiona). Stabilne wydanie później, zbiorczo.

## Sesja 17 — osobne wersje i wydania serwera i firmware (2026-12-14, gałąź `feat/release-split`)

- Polecenie właściciela: rozdzielić wersjonowanie serwera i firmware (propozycja z sesji 15: jedno repozytorium,
  osobne ścieżki wydań). Zapisane jako ADR-038.
- Firmware bez zmian w procesie: `VERSION`, tagi `v*`, HIL, Promote, instalator. `release.yml` nie buduje już obrazu
  ani paczki serwera; tytuł wydania „GardenControl Firmware X” (także po Promote i w nagłówku notatek).
- Serwer: `server/VERSION` = `0.5.0-dev` (obraz kopiuje go jako `/app/VERSION`; w repozytorium `gcserver` znajduje go
  przed głównym `VERSION`), nowy `release-server.yml` na tagi `server-vX.Y.Z` (testy serwera, E2E z symulatorem,
  UI → obraz: test dymny i skan → GHCR z atestacją → paczka → wydanie, nigdy *Latest*; opublikowanego wydania nie
  nadpisze), `scripts/package_server_release.py` (pakowanie serwera wydzielone z `package_release.py`),
  `server/CHANGELOG.md`. Zakładka System serwera: „Wersja serwera” (wcześniej nieprzetłumaczone „Version”).
- CI: obszar `docker` (obraz `edge`) bez głównego `VERSION`; `docker_smoke.sh` porównuje z `server/VERSION`;
  `collect_releases.sh` liczy do limitu tylko tagi firmware.
- Środowisko `release` nie ma reguł gałęzi/tagów (sprawdzone przez API), więc tagi `server-v*` mogą z niego korzystać.
- Lista wydań firmware w serwerze (gałąź `feat/server-fw-release-list`, ADR-039): `GET /api/firmware/releases`
  (administrator; GitHub API, pamięć 10 min, odświeżenie co 30 s) i lista rozwijana w Ustawienia → Firmware z ręcznym
  tagiem jako zapasem. Na demo (dwa symulatory, prawdziwe wydania `bgga/GardenControl`): 5 wydań od `v0.4.0-rc.1`
  do `v0.4.3`, import `v0.4.1` z listy → obraz zweryfikowany (`1665649068d8…`), oznaczony „pobrane”, dostępny do
  wysyłki; audyt 390 px bez przewijania w poziomie i błędów konsoli; PL i EN sprawdzone.
- Znaleziony przy testach błąd: `ApiError(status, code, **extra)` z polem `status` w `extra` dawał `TypeError` (HTTP
  500) — dotyczyło dodawania sterownika przy błędzie HTTP `/info` i importu przy błędzie HTTP GitHub. Parametry
  `ApiError` są teraz positional-only; test regresji w `test_devices.py`.
- Serwer: 79 testów (było 67).

## Sesja 18 — uzbrojenie i wznowienie po zaniku zasilania (2026-12-14, gałąź `feat/power-loss-restore`)

- Decyzja właściciela: po zaniku zasilania sterownik ma się ponownie uzbrajać i dokańczać przerwane podlewanie.
  Na pytania: obie opcje domyślnie wyłączone, limit wznowienia 60 min. Zapisane jako ADR-040 (ADR-013 bez opcji
  obowiązuje dalej), SAFETY.md uzupełniony.
- Rdzeń: `gc/power_state.hpp` (rekord `pl_state`: tryb, rewizja konfiguracji, przerwana sekcja z czasem
  podlewania, kolejka, liczba wznowień, czas zapisu), `Controller::import_power_state` / `power_state_due` /
  `export_power_state` (zapis przy każdej zmianie przebiegu i co 30 s podlewania), plan przy `boot()`,
  uzbrojenie po ustabilizowaniu wejść (do 12 s; te same warunki co ręczne), wznowienie przy znanym czasie w limicie
  (bez czasu czeka do upływu limitu), najwyżej 3 wznowienia jednego przebiegu. Konfiguracja `power_loss`
  (`rearm`, `resume`, `resume_window_min` 5–240), sekcja tylko dla sesji hasłem. `GET status` → `boot.rearm_pending`,
  `resume_pending`, `resume_until`. Zdarzenia `interrupted` dla przerwanej sekcji i programu przy każdym starcie
  (uwaga z HIL-20), decyzje jako `info` `power_*`.
- Ustalenie: ESP32-S3 zgłasza przycisk RESET (EN) jako `poweron` (sesja stołowa 2), więc przycisk działa jak zanik
  zasilania; do zatrzymania służy STOP (zapisuje rozbrojenie). Opisane w panelu, SAFETY.md i ADR-040.
- Płytka: rekord czytany z NVS przed `engine.boot()`, zapisywany przez zadanie serwisowe przed `sched_fired`.
  Symulator: restart procesu = `poweron`, `sim/reboot` = `sim_reboot` (bez uzbrojenia).
- Panel: karta „Po zaniku zasilania” w Konfiguracja → Ogólne, informacja na pulpicie, gdy uzbrojenie lub wznowienie
  czeka (Playwright: karta, komunikat walidacji `requires_rearm`, 390 px bez przewijania w poziomie).
- Symulator przez REST: `auto`, sekcja 120 s, po 36 s SIGKILL procesu, ponowny start → `auto`, w historii
  `zone_stopped interrupted poweron 30`, `power_rearmed auto`, `power_resumed 1 steps`, sekcja dalej 90 s; STOP
  rozbraja.
- Testy: `tests/test_power_loss.cpp` (10 przypadków) i sekcja `power_loss` w teście sekcji chronionych przed tokenem.
  `gc-verify`: `gc_tests` 162 ×3 (Debug, ASan+UBSan, TSan), symulacje awarii, E2E MQTT, serwer 79, E2E serwera,
  vitest 17, lint (po zmianie kolejności pól `Controller` dla `optin.performance.Padding`), UI, firmware 0 ostrzeżeń.
  Obrazy: sterownik 1 210 496 B (62 % slotu wolne, +13 KB), commissioning 880 800 B.
- Bramka HIL: nowy HIL-28 (dziewięć przypadków, w tym przycisk RESET, restart z panelu, wejście STOP, brak SNTP,
  brownout), wymagany od firmware 0.5.0 (`SINCE` w `check_hil_report.py`, `checklist_drift()` pusta).
  **Niewykonany — UNVERIFIED_HARDWARE.**
- PR #36 scalony (`66598c0`), CI na `master` zielone. Właściciel zlecił pre-release: `VERSION` 0.5.0-rc.1, sekcja
  `[0.5.0-rc.1]` w CHANGELOG, wiersz w tabeli README; tag `v0.5.0-rc.1` po scaleniu PR z wersją. Do wgrania przez
  panel i przejścia HIL-28 na płytce; opcje włącza się w Konfiguracja → Ogólne → „Po zaniku zasilania”.

## Sesja 19 — szybki test sekcji, Cycle & Soak, liczniki eksploatacyjne (2026-12-14/15, PR #38, wydanie `v0.5.0-rc.2`)

- Prośby właściciela 2026-12-14 („do opracowania przez noc”): szybki test przekaźników i zaworów w trybie
  serwisowym (każda sekcja 10 s, bez przerwy), Cycle & Soak z możliwością przeplatania sekcji, liczniki
  eksploatacyjne przekaźników i elektrozaworów. Decyzje i założenia: ADR-041, ADR-042, ADR-043 (podjęte samodzielnie
  jako odwracalne, potwierdzone przez właściciela 2026-12-15 — lista niżej).
- **Szybki test (ADR-041):** `POST service/test` (`duration_s` 1–`service_max_s`, domyślnie 10), `service/test/stop`,
  `GET status` → `service_test{total,done,duration_s}`. Wszystkie włączone sekcje w kolejności konfiguracji, bez
  `gap_s`, break-before-make bez zmian (OFF potwierdzony odczytem, potem ON następnej), zawór główny otwarty do końca.
  Panel: karta „Szybki test sekcji” na pulpicie w trybie serwisowym.
- **Cycle & Soak (ADR-042):** `zones[].cycle_s` (0 = wył., 60…`max_s`), `zones[].soak_s` (60…14400), `programs[].interleave`
  (domyślnie `true`). Krok dzielony na równe cykle (osobne pozycje kolejki, przebieg ≤ 32 — `too_many_cycles`),
  wybór cyklu tylko w przebiegu z początku kolejki, nowa faza `soak` (wszystko zamknięte, okres pracy się kończy).
  Cykle w rekordzie `pl_state` (pola opcjonalne, stare rekordy czytane jak dotąd), po wznowieniu pełne wsiąkanie.
  `program_started`/`program_finished` raz na przebieg; program „w toku” (REST `programs`, MQTT) także w czasie
  wsiąkania. Panel: pola w Konfiguracja → Sekcje / Programy, odliczanie wsiąkania na pulpicie, numer cyklu.
  Serwer: faza `soak` w typach i PL/EN, schemat `state`.
- **Liczniki (ADR-043):** obserwator `SafeOutputs` (każda zmiana stanu kanału przez `set_state`), `gc/usage.hpp`:
  przekaźnik (załączenia, czas), sekcja (otwarcia, czas), zawór główny; data początku; NVS `op_counters` przez
  zadanie serwisowe najwyżej co 60 s; `GET usage`, `POST usage/reset` (tylko sesja hasłem). Panel: System → Liczniki.
- **Symulator przez REST** (port testowy, katalog tymczasowy): test 4 sekcji × 3 s — sekcje kolejno bez przerwy,
  K8 (zawór główny) do końca, `service_test_finished completed`; program z sekcją 1 (120 s, cykl 60 s, wsiąkanie
  120 s) i sekcją 2 (30 s), przeplatanie: cykl 1 (0–61 s), sekcja 2 (63–93 s), `soak` z zamkniętym zaworem
  głównym do 181 s, cykl 2 (182–242 s), jeden `program_started` i `program_finished`; zła konfiguracja (`cycle_s` 30)
  → `422` z polami; test w trybie ręcznym → `409 service_mode_required`. Playwright 390 px: karta testu z postępem,
  odliczanie wsiąkania, pola Cycle & Soak, podstrona Liczniki bez przewijania w poziomie, konsola bez błędów.
- **Bramka HIL:** nowe HIL-29 (szybki test, Cycle & Soak na płytce) i HIL-30 (liczniki w NVS po restarcie i zaniku
  zasilania), wymagane od 0.5.0 (`SINCE`, `checklist_drift()` pusta). **Niewykonane — UNVERIFIED_HARDWARE.**
- **Testy** (`gc-verify` na czystym drzewie, commit `2dad347`): `gc_tests` 186 przypadków ×3 (Debug, ASan+UBSan,
  TSan; wcześniej 162), symulacje awarii ALL PASS, E2E MQTT PASS, serwer 79 passed, E2E serwera PASS, vitest 17,
  lint PASS (po przestawieniu pól `Controller` dla `optin.performance.Padding`), build UI + CSP OK, firmware
  0 ostrzeżeń. Obrazy: sterownik 1 228 080 B (61 % slotu wolne, +17 KB), commissioning 880 736 B.
  Lokalny `dist/0.5.0-rc.1/` nadpisany obrazem tej gałęzi (`VERSION` bez zmian, jak między poprzednimi wydaniami);
  artefakty wydania `v0.5.0-rc.1` na GitHubie bez zmian.
- **Decyzje potwierdzone przez właściciela (2026-12-15, „Pasuje”):** test pomija sekcje wyłączone i nie dotyka przekaźników bez sekcji;
  bez przerwy tylko między sekcjami testu, zawór główny otwarty przez cały test; Cycle & Soak tylko w programach
  (nie ręczny start sekcji ani test); przeplatanie domyślnie włączone; w czasie wsiąkania zawór główny zamknięty;
  cykle równe; zerowanie liczników tylko sesją hasłem; zapis liczników najwyżej co minutę.
- **Wysyłka:** PR #38 scalony 2026-12-15 (`2187e7d`), CI na `master` zielone (Security po ponownym uruchomieniu —
  przejściowy błąd 403 przy pobieraniu `actionlint` z GitHub Releases), obraz serwera `edge` z atestacją `2187e7d`.
  Właściciel zlecił pre-release do instalacji przez serwer: `VERSION` 0.5.0-rc.2, sekcja `[0.5.0-rc.2]` w CHANGELOG,
  wiersz w tabeli README; tag `v0.5.0-rc.2` po scaleniu PR z wersją.
- **Nie wykonano / dalej:** HIL-28…30 na płytce;
  GardenControl Server bez widoku liczników i bez przycisku testu (backlog); progi zużycia przekaźników i alarmy (P2);
  liczniki w Home Assistant (MQTT) — backlog.

## Sesja 20 — MQTT w czasie podlewania: opóźnienie 25–30 s i utracony stan programu (2026-12-15, PR #40, wydanie `v0.5.0-rc.3`)

- Zgłoszenie właściciela: serwer pokazywał „Program 1 — pracuje”, a sterownik (0.5.0-rc.1) był bezczynny.
- Diagnoza (baza serwera, tylko odczyt): program z harmonogramu 06:20–06:30 zakończył się poprawnie
  (`program_finished completed`). Każde zdarzenie programu dotarło przez MQTT 25–30 s po czasie sterownika, część
  tylko przez REST (`history?since=`, bez `boot_id`). Przed startem programu opóźnienia nie było.
- Przyczyna (ESP-IDF 5.5.6, `components/mqtt/esp-mqtt/mqtt_client.c`): zadanie esp-mqtt wysyła z outboxu jedną
  wiadomość na przebieg pętli i czeka na dane z brokera do `MQTT_POLL_READ_TIMEOUT_MS` (1000 ms). QoS 0 nie budzi
  pętli, więc około jednej wiadomości na sekundę, przy `B/state` i stanie aktywnej sekcji co sekundę w trakcie
  podlewania. Wiadomości starsze niż 30 s (`OUTBOX_EXPIRED_TIMEOUT_MS`) esp-mqtt usuwa bez zgłoszenia. Utracone
  `{"running":false}` zostało na brokerze (retained), bo mostek publikuje stan programu tylko po zmianie.
- Poprawka (ADR-044): `CONFIG_MQTT_USE_CUSTOM_CONFIG=y`, `CONFIG_MQTT_POLL_READ_TIMEOUT_MS=20`,
  `CONFIG_MQTT_REPORT_DELETED_MESSAGES=y` (sprawdzone w `build-esp/config/sdkconfig.h`; wygaśnięcie po 30 s bez
  zmian); `MQTT_EVENT_DELETED` → diagnostyka `mqtt.outbox_deleted` i `MqttBridge::on_publish_lost()` (ponownie
  stan, meta, sekcje i programy, najwyżej raz na 10 s); stany sekcji i programów co 5 min także bez zmiany;
  `mqtt.publish_lost` w diagnostyce urządzenia i symulatora. Nowy HIL-31, wymagany od 0.5.0 (`SINCE`,
  `checklist_drift()` pusta).
- **Testy** (`gc-verify` na czystym drzewie, commit `436676e`): `gc_tests` 188 przypadków ×3 (Debug, ASan+UBSan,
  TSan; wcześniej 186; nowe: utracony stan programu naprawiony odświeżaniem, zgłoszona utrata → ponowne wysłanie
  z limitem), symulacje awarii ALL PASS, E2E MQTT PASS, serwer 79 passed, E2E serwera PASS, vitest 17, lint PASS
  (pole `resend_pending_` w istniejącej luce wyrównania, `optin.performance.Padding`), build UI + CSP OK, firmware
  0 ostrzeżeń. Obrazy: sterownik 1 228 496 B (61 % slotu wolne, +416 B), commissioning 880 736 B. Lokalny
  `dist/0.5.0-rc.2/` nadpisany obrazem tej gałęzi; wydanie `v0.5.0-rc.2` na GitHubie bez zmian.
- **Na płytce niesprawdzone (UNVERIFIED_HARDWARE, HIL-31).** Doraźnie nieaktualne „pracuje” znika po ponownym
  połączeniu MQTT sterownika (np. restart lub aktualizacja), bo wtedy wysyła wszystkie stany od nowa.
- **Wysyłka:** właściciel zatwierdził push, scalenie i wydanie („wypuszczaj, scalaj i będę testował”). PR #40
  scalony (`e7ecd5a`); pre-release: `VERSION` 0.5.0-rc.3, sekcja `[0.5.0-rc.3]` w CHANGELOG, wiersz w tabeli
  README; tag `v0.5.0-rc.3` po scaleniu PR z wersją.
- **Dalej:** właściciel wgrywa rc.3 przez serwer i testuje; HIL-31 (opóźnienie zdarzeń w bazie serwera,
  `mqtt.outbox_deleted`), HIL-28…30 na płytce.

## Sesja 21 — serwer: domyślnie najnowszy stabilny firmware, usuwanie obrazów (2026-12-15, gałąź `feat/server-firmware-defaults-delete`)

- Właściciel wgrał `v0.5.0-rc.3` przez serwer (sterownik zgłasza `0.5.0-rc.3`). Prośby: w zakładce wgrywania
  firmware domyślnie najnowsza stabilna wersja; pobrane obrazy do usunięcia.
- Ustawienia → Firmware: lista wydań do pobrania i obraz do wysłania domyślnie wskazują najnowsze wydanie stabilne
  (nie pre-release; oznaczenie z listy wydań GitHub, bez listy — najnowszy obraz). Obrazy do wysłania od najnowszej
  wersji, z oznaczeniem stabilne/pre-release (`server/frontend/src/lib/firmware.ts`, kolejność wersji jak
  `firmware.version_key`). Przycisk kosza przy obrazie (administrator, potwierdzenie); `DELETE /api/firmware/{id}`
  odrzuca obraz w trakcie wysyłania (`409 image_in_use`), zadanie wysyłki podaje `image_id`. Na telefonie tabela
  obrazów: wersja, stan, kosz.
- **Testy** (`gc-verify`, commit `d0f483f`): serwer 81 passed (wcześniej 79; nowe: usuwanie z odmową w trakcie
  wysyłki, `image_id` zadania), E2E MQTT i serwera PASS, vitest 20 (wcześniej 17; kolejność wersji, domyślne wydanie
  i obraz), typecheck, ruff, build UI + CSP OK. Izolowane demo (`gc-ui-check`): domyślnie `v0.4.1 · stabilne` przy
  pobieraniu i wysyłaniu mimo pobranego `0.5.0-rc.3`, usunięcie obrazu z potwierdzeniem, flaga „pobrane” znika;
  audyt 9 stron przy 390 px bez przewijania w poziomie i błędów konsoli; zrzuty 390 i 1280 px w `.playwright-mcp/`.
- **Nie wykonano / dalej:** push, PR, scalenie i przebudowa serwera w LAN wymagają zgody właściciela. Pomiar MQTT
  (HIL-31) po pierwszym podlewaniu na rc.3: opóźnienie zdarzeń w bazie serwera i `mqtt.outbox_deleted`.
- **Wysyłka i płytka:** PR #42 scalony (`43b04a6`), CI na `master` zielone, obraz `edge` z atestacją `43b04a6`; serwer
  w LAN przebudowany z `master` (zdrowy, 0.5.0-dev, MQTT połączone, zasoby zgodne z lokalnym buildem).
- **HIL-31 pass** (0.5.0-rc.3 na płytce): program 8 kroków / 32 cykle Cycle & Soak, 67 zdarzeń przez MQTT
  z opóźnieniem 0–1 s (rano na rc.1: 25–30 s), `outbox_deleted`/`publish_lost` = 0, „pracuje” znika po
  zakończeniu. Szczegóły: `HARDWARE_VALIDATION.md` rozdz. 5. HIL-28, 29, 30 nadal niewykonane.


## Sesja 22 — przycisk uzbrojenia i kolory diody dla trybów (2026-12-16, wydanie `v0.5.0-rc.4`)

- Prośba właściciela: uzbrajanie sterownika przyciskiem na wejściu, tak jak STOP, z potwierdzeniem diodą i brzęczykiem;
  osobny kolor diody dla każdego stanu, żeby stan był widoczny bez telefonu i komputera.
- Wejście z funkcją `arm` (ADR-045): przytrzymanie 1 s → tryb automatyczny na warunkach uzbrojenia z panelu. Tylko
  świeże wciśnięcie, STOP anuluje przytrzymanie, tylko styk NO. Potwierdzenie `armed` (zielona, szybkie miganie 2 s,
  dźwięk krótki i długi), odmowa `arm_refused` (czerwona, szybkie miganie, dwa długie), także w ciszy nocnej;
  wyłącznik `signals.beep_arm`.
- Dioda: rozbrojony żółta, ręczny fioletowa, serwis turkusowa, automat zielona, podlewanie niebieska (`#0000ff`);
  ostrzeżenie, awaria i STOP czerwone, rozróżniane miganiem. `signals.led`: `disarmed`/`manual_idle`/`service_idle`
  zamiast `standby`. Lista kolorów w panelu: Konfiguracja → Sygnalizacja.
- Przy okazji poprawiony wcześniejszy błąd panelu: opis diody na pulpicie zostawał nieaktualny (np. „czerwona — STOP”).
- **Testy** (`gc-verify` na czystym drzewie, commit `1eaf477`): `gc_tests` 197 przypadków ×3 (Debug, ASan+UBSan, TSan;
  wcześniej 188; nowe: 8 w `test_arm_button.cpp`, kolory trybów), symulacje awarii ALL PASS, E2E MQTT PASS, serwer
  81 passed, E2E serwera PASS, vitest 20, lint PASS, build UI + CSP OK, firmware 0 ostrzeżeń. Obrazy: sterownik
  1 230 128 B (61 % slotu wolne, +1632 B), commissioning 880 736 B. Symulator przez REST: krótkie wciśnięcie,
  uzbrojenie, odmowa przy wciśniętym STOP, odrzucenie styku NC; panel 390 px bez przewijania w poziomie. Lokalny
  `dist/0.5.0-rc.3/` nadpisany obrazem tej gałęzi; wydanie `v0.5.0-rc.3` na GitHubie bez zmian.
- **Na płytce niesprawdzone (UNVERIFIED_HARDWARE):** nowy HIL-32, wymagany od 0.5.0 (`SINCE`, `checklist_drift()` pusta).
- **Wysyłka:** właściciel zatwierdził push, PR, scalenie i pre-release. Wersja w tym samym PR: `VERSION` 0.5.0-rc.4,
  sekcja `[0.5.0-rc.4]` w CHANGELOG, wiersz w tabeli README; tag `v0.5.0-rc.4` po scaleniu.
- **Dalej:** właściciel wgrywa rc.4 przez serwer i testuje; HIL-28, 29, 30, 32 na płytce.

## Sesja 23 — aktualizacja firmware przy włączonym MQTT (2026-12-16, wydanie `v0.5.0-rc.5`)

- Zgłoszenie właściciela: `v0.5.0-rc.4` się nie wgrywa; sterownik `reset_abnormal task_wdt`, serwer
  `device_unreachable`. Z historii zdarzeń: 4 próby przy połączonym MQTT (3 z serwera, 1 z panelu) kończyły się
  resetem po 5–6 s od `ota_started`; po wyłączeniu MQTT ta sama droga (panel) przeszła w 9 s. Zawodził firmware
  odbierający (rc.3), obraz rc.4 nie zdążył wystartować.
- Przyczyna i poprawka: ADR-046 — regresja po ADR-044 (częstsze budzenie MQTT przy małym zapasie czasu w odbiorniku).
  Odbiornik robi przerwę 20 ms co najwyżej co 100 ms zapisu. Zrzutu awarii (`coredump`) nie odczytano; wniosek
  z porównania prób i z kodu ESP-IDF.
- Dlaczego nie wykryto wcześniej: HIL-26 (aktualizacja) wykonano na 0.4.0, przed zmianą MQTT w rc.3, a host nie
  odtwarza obciążenia rdzeni. Nowy HIL-33, wymagany od 0.5.0 (`SINCE`, `checklist_drift()` pusta).
- Diagnostyka rc.3 po 36 h 46 min bez błędów i obserwacje przycisku z historii: `HARDWARE_VALIDATION.md` rozdz. 5.
- **Testy** (`gc-verify` na czystym drzewie, commit `5fed8ab`): `gc_tests` 198 przypadków ×3 (Debug, ASan+UBSan, TSan;
  wcześniej 197; nowy test nie przechodzi bez poprawki), symulacje awarii ALL PASS, E2E MQTT i serwera PASS, serwer
  81 passed, vitest 20, lint PASS, firmware 0 ostrzeżeń.
- Aktualizacja z rc.3 i rc.4 wymaga wyłączenia MQTT na czas wysyłania.
- **Wysyłka:** właściciel zatwierdził push, PR, scalenie i pre-release; PR #45 scalony (`60e9359`), wydanie
  `v0.5.0-rc.5` opublikowane.
- **Na płytce (2026-12-17):** rc.5 wgrane; ponowna wysyłka z serwera przy połączonym MQTT przeszła w 10 s bez
  `task_wdt`. HIL-32 pass (historia zdarzeń
  i obserwacja właściciela). **Dalej:** HIL-33 z panelu, HIL-28, 29, 30.

## Sesja 24 — dni podlewania, okres w roku i korekty (2026-12-17, gałąź `feat/schedule-rules-seasonal`, wersja 0.5.0-rc.6)

- PR #46 (wyniki HIL-32 i część HIL-33) scalony za zgodą właściciela (`58f0598`), `master` zielony.
- Decyzja właściciela: przed stabilnym 0.5.0 dodać bogatszy harmonogram i korektę sezonową, po południu testy na płytce
  i wydanie stabilne. Nie weszły: wstrzymanie harmonogramu do daty i opóźnienie po deszczu (backlog).
- **Dni podlewania (ADR-047):** dni tygodnia, co N dni od daty, nieparzyste, parzyste; program tylko w części roku (też
  przez Nowy Rok). Start ręczny działa zawsze. Najbliższy start widać do 366 dni naprzód (dotąd 8).
- **Korekty (ADR-048):** globalna × miesiąc × sekcja, potem limit `max_s`. Walidacja liczy miesiąc z najwyższą korektą.
- Panel: karta „Korekta czasu podlewania”, korekta przy sekcji, reguła dni i okres przy programie, czas „dziś z korektą”.
  Serwer: te same pola w edytorze i podglądzie (ukryte dla starszego firmware), kalendarz liczy nowe reguły; przy okazji
  kalendarz dolicza przerwy między cyklami Cycle & Soak.
- **Testy** (`gc-verify`, drzewo przed commitem): `gc_tests` 214 przypadków ×3 (Debug, ASan+UBSan, TSan; wcześniej 198),
  symulacje awarii ALL PASS, E2E MQTT i serwera PASS, serwer 83 passed (wcześniej 81), vitest 24 (wcześniej 20), lint
  PASS, build UI + CSP OK, firmware 0 ostrzeżeń. Obrazy: sterownik 1 236 176 B (61 % slotu wolne), commissioning
  880 736 B.
- Symulator i izolowane demo: projekt z serwera → sterownik, te same terminy w kalendarzu i `next_runs`; przebieg
  w grudniu przy 50 % miesiąca i 120 % sekcji: 600 s → 360 s. Panel i serwer przy 390 px bez przewijania w poziomie.
- **Na płytce niesprawdzone (UNVERIFIED_HARDWARE).** Bez nowego testu HIL: to logika rdzenia, bez nowego sprzętu.
- PR #47 scalony (`45dac39`), pre-release `v0.5.0-rc.6` opublikowany, serwer w LAN przebudowany z tego commita.
- **HIL-33 pass:** rc.6 wysłany z panelu przy połączonym MQTT, przyjęty w 11 s, bez `task_wdt` (historia zdarzeń
  serwera).
- **Dalej:** na płytce HIL-29, HIL-30, HIL-28, a przy okazji program z korektą miesięczną. Potem wydanie 0.5.0
  z raportem HIL i Promote.

## Sesja 25 — czytelny widok sterownika w serwerze (2026-12-17, gałąź `feat/server-device-view`, serwer 0.5.0-rc.1)

- Prośba właściciela: zakładka Konfiguracja była zbitym tekstem, Dane sekcji i Polecenia też mało czytelne. Zmiany:
  `server/CHANGELOG.md` → „Zmieniono”. Tylko interfejs serwera; API, protokół i firmware bez zmian.
- `pages/Device.tsx` podzielony: zakładki w `pages/device/` (`ConfigTab`, `ConfigEditor`, `ZoneMetaTab`, `CommandsTab`).
  Czas programu z korektą liczony jak `adjusted_step_seconds()` w firmware, z miesiącem w strefie sterownika.
- **Testy:** `gc-verify`: vitest 33 (wcześniej 24), typecheck, linki w dokumentacji, build UI i CSP — PASS;
  po zmianie wersji także serwer 83 passed i E2E serwera PASS. Rdzeń firmware bez zmian.
- Izolowane demo (dwa symulatory, 8 sekcji, 3 programy): projekt → sterownik, pola spoza edytora (cykl, przeplatanie)
  bez zmian, zapis danych sekcji; 360–1280 px bez przewijania w poziomie, tryb jasny i ciemny, PL i EN, konsola bez
  błędów.
- **Wersja serwera:** `server/VERSION` 0.5.0-dev → 0.5.0-rc.1 (przypomnienie właściciela o osobnym wersjonowaniu,
  ADR-038). `VERSION` firmware bez zmian (0.5.0-rc.6). Wydanie `server-v0.5.0-rc.1` (pre-release) opublikowane.
- PR #48 scalony (`fe1a185`), serwer w LAN przebudowany.

## Sesja 26 — mapa ogrodu z informacjami (2026-12-17, gałąź `feat/server-garden-map`, serwer 0.5.0-rc.2)

- Decyzja właściciela: mapa interaktywna, ale tylko z informacjami, bez uruchamiania. Zmiany: `server/CHANGELOG.md`.
- Następny start podaje sterownik (`next_run` programu), serwer dobiera tylko sekcję i czas po korekcie. Ostatnie
  podlewanie to suma z dnia w strefie sterownika, bo Cycle & Soak dzieli jedno podlewanie na kilka przebiegów.
- Przy okazji: terminy programów sterownika połączonego tylko przez REST (wcześniej znikały).
- **Testy:** `gc-verify`: serwer 87 passed (wcześniej 83), E2E MQTT i serwera PASS, vitest 43 (wcześniej 33), lint, build UI
  i CSP — PASS.
- Izolowane demo z planem: wybór na planie i na liście, sekcja w kształcie L, rysowanie z cofnięciem punktu, telefon
  390 px, tryb ciemny; zero poleceń wysłanych z mapy, konsola bez błędów.
- PR #49 scalony (`d1729ea`), serwer w LAN przebudowany, wydanie `server-v0.5.0-rc.2` (pre-release) opublikowane.

## Sesja 27 — panel sterownika w stylu serwera (2026-12-17, gałąź `feat/panel-look`, firmware 0.5.0-rc.7)

- Decyzja właściciela: wygląd panelu zbliżony do serwera jeszcze przed stabilnym 0.5.0, bez statystyk i innych funkcji
  serwera (ADR-049). Zmienione tylko `web/`; kod sterowania, API i konfiguracja jak w rc.6.
- Symulator, kliknięcia w przeglądarce: logowanie i błędne hasło, STOP, odmowa startu, tryby z potwierdzeniem, start
  i stop sekcji, zapis konfiguracji (dni, przełącznik, kolejność kroków), błędy walidacji, szybki test, awaria
  z alarmami. 10 widoków od 320 do 1280 px bez przewijania w poziomie, jasny i ciemny, konsola bez błędów.
- **Testy:** `gc-verify`: `gc_tests` 214 przypadków ×3 (bez zmian), symulacje awarii ALL PASS, vitest 43, lint, build UI
  i CSP — PASS, firmware 0 ostrzeżeń. Obraz sterownika 1 240 880 B (+4 704 B, 61 % slotu wolne). Panel po kompresji
  około 41 KB.
- **Na płytce niesprawdzone (UNVERIFIED_HARDWARE).** Wyniki HIL-31…33 z wcześniejszych rc zostają: kod sterowania się
  nie zmienił.
- **Dalej:** wydanie `v0.5.0-rc.7`, wgranie na płytkę i na niej HIL-29, HIL-30, HIL-28, potem stabilne 0.5.0.

## Sesja 28 — HIL-28, HIL-29 i HIL-30 na płytce (2026-12-17, gałąź `docs/hil-0.5.0-rc.7`, firmware 0.5.0-rc.7)

- Próby wykonał właściciel, bez zaworów; czasy i zdarzenia odczytane z historii serwera. Szczegóły:
  [`HARDWARE_VALIDATION.md`](HARDWARE_VALIDATION.md), rozdz. 5.
- **HIL-29 pass:** szybki test, przerwanie, STOP, Cycle & Soak z przeplataniem i bez.
- **HIL-30 pass:** liczniki bez zmian po restarcie programowym i zaniku zasilania, zerowanie działa.
- **HIL-28 pass z ograniczeniem (ADR-050):** po płytkim spadku napięcia pracujące przekaźniki włączają się na chwilę,
  zanim firmware wystartuje. Próba RESET pominięta, restart z panelu usunięty z listy — decyzje właściciela.
- Wszystkie testy wymagane od 0.5.0 (HIL-28…33) mają wynik pass. Kod bez zmian, tylko dokumentacja.
- **Do poprawy po 0.5.0:** tekst panelu „Po zaniku zasilania” wspomina o restarcie z panelu, którego nie ma.
- **Dalej:** w sobotę zamrożenie zmian i noc pracy, w niedzielę 2026-12-20 wydanie 0.5.0, sprawdzenie jego obrazu na
  płytce, raport HIL (z ograniczeniami HIL-04 i ADR-050) i Promote. Próba z wodą nadal przed nami.

## Sesja 29 — wydanie 0.5.0 (2026-12-19, gałąź `release/0.5.0`, firmware 0.5.0, serwer 0.5.0)

- Właściciel przyspieszył wydanie stabilne z niedzieli na sobotę. Kod bez zmian od `v0.5.0-rc.7` i `server-v0.5.0-rc.2`;
  nowe są tylko numery wersji, dokumentacja i status sprzętu.
- **Status sprzętu (ADR-051, decyzja właściciela):** raport `docs/hil-reports/0.5.0-rc.7.json` z wynikami HIL-28…33 daje
  w obrazie 0.5.0 `HIL_VALIDATED`; `check_hil_report.py` na pobranym wydaniu rc.7: zaliczony.
- **Noc pracy zaliczona na rc.7:** 37 h 49 min bez restartu, dwie noce
  ([`HARDWARE_VALIDATION.md`](HARDWARE_VALIDATION.md), rozdz. 5).
- PR #54 scalony (`5ab9224`), CI na `master` zielone. `server-v0.5.0` opublikowany (wydanie zwykłe), `v0.5.0`
  opublikowany jako pre-release; obrazy bajtowo identyczne z lokalnym buildem, strona instalatora przebudowana.
- **Obraz 0.5.0 na płytce (zdalnie, 2026-12-19):** aktualizacja z serwera przy połączonym MQTT, sekcja ze STOP, program
  z harmonogramu, diagnostyka bez błędów (`HARDWARE_VALIDATION.md`, rozdz. 5). Raport
  [`hil-reports/0.5.0.json`](hil-reports/0.5.0.json), bramka na plikach wydania zaliczona.
- PR #55 z raportem scalony, Promote `v0.5.0` zatwierdzony przez właściciela: wydanie stabilne (*Latest*). Notatki wydania
  uzupełnione o ograniczenie z ADR-050.
- **Przegląd dokumentacji (prośba właściciela):** 0.5.0 jako wersja stabilna we wszystkich dokumentach, wyniki HIL-28…33
  w `SAFETY.md` i `TESTING.md`, OTA w `HYBRID_ARCHITECTURE.md`, stan P1 w `REQUIREMENTS.md`, sekcje „Stan funkcji”
  i „Następne kroki” w tym pliku, nowe zrzuty serwera z symulatora 0.5.0.
- **Po wydaniu (decyzja właściciela 2026-12-19):** RS485 na płytce, moduł wejść analogowych Waveshare 25821 i czujnik
  ciśnienia 0–16 bar, 4–20 mA.

## Sesja 30 — RS485, etap 1: magistrala, wykrywanie modułów, zakładka (2026-12-19, gałąź `feature/rs485`, firmware 0.6.0-rc.1)

- Decyzja właściciela: najpierw sama obsługa RS485 z osobną zakładką (wykrywanie i konfiguracja modułów), czujnik
  ciśnienia później, przy płytce. Zakres i powody: ADR-052.
- **Firmware:** `gc::Rs485Manager` (rdzeń) i `gcp::UartRs485Port` (urządzenie), zadanie `gc_rs485` tworzone przy pierwszym
  włączeniu magistrali. Tylko odczyty FC03/FC04. Sekcja konfiguracji `rs485`, domyślnie wyłączona, zmiana tylko z sesji
  hasła. `GET rs485`, `POST rs485/scan`, `rs485` w diagnostyce. Echo transceivera wykrywane samo.
- **Panel:** zakładka RS485: magistrala, wyszukiwanie z postępem, moduły z odczytami ośmiu wejść, opis podłączenia. Przy
  okazji naprawione nadpisywanie zmian z serwera przez otwartą stronę konfiguracji i dolny pasek na telefonie.
- **Dokumentacja producenta:** GPIO17/18 bez pinu kierunku potwierdza demo (8N1); moduł 25821 fabrycznie 9600 8N1, zasilanie
  7–36 V. Adres fabryczny, kolejność zacisków i stan zworki 120 Ω nieopisane — do sprawdzenia na płytce (`HARDWARE.md`).
- **Testy:** `gc_tests` 223 przypadki ×3 (+9, w tym ASan+UBSan i TSan), symulacje awarii i E2E MQTT PASS, pytest 87, E2E
  serwera PASS, vitest 43, lint i CSP PASS, firmware 0 ostrzeżeń. Obraz sterownika 1 269 728 B (+28 848 B, 60 % slotu
  wolne). Symulator: włączenie, wyszukiwanie, dodanie, odcięcie i powrót modułu przez REST i w przeglądarce, 320–1280 px,
  PL i EN; STOP w trakcie wyszukiwania 0–1 ms.
- **Na płytce niesprawdzone (UNVERIFIED_HARDWARE):** nowy HIL-34, wymagany od 0.6.0.
- **Dalej:** HIL-34 z modułem 25821, potem etap 2 (zakres 4–20 mA, bary, historia, alarm).

## Sesja 31 — deszcz przerywa program z harmonogramu (2026-12-19, gałąź `feature/rain-interrupt`, firmware 0.6.0-rc.2)

- Zachowanie uzgodnione z właścicielem 2026-12-17, opóźnienie 60 s i start prac potwierdzone 2026-12-19 (ADR-053).
- **Rdzeń:** `Controller::rain_step()` kończy przebiegi o źródle `schedule`, gdy wejście `rain` jest aktywne przez
  `rain.delay_s`; zamykanie tą samą ścieżką co normalny koniec sekcji. Sekcja konfiguracji `rain`, zmiana tylko z sesji
  hasła. `rain.interrupt_in_s` w `GET status`.
- **Panel:** ustawienie w Konfiguracja → Wejścia, odliczanie na pulpicie, powód „deszcz” w historii.
- **Testy:** `gc_tests` 235 przypadków ×3 (+12); cztery celowe usterki logiki wykryte przez nowe testy. Symulacje awarii
  i E2E PASS, pytest 87, vitest 43, lint PASS, firmware 0 ostrzeżeń, obraz sterownika 1 272 784 B (+3 056 B). W symulatorze
  program z harmonogramu przerwany po ustawionym czasie, tryb automatyczny zachowany.
- **RS485 na płytce bez modułu (0.6.0-rc.1):** port działa, wyszukiwanie 1–247 bez błędów (`HARDWARE_VALIDATION.md`, rozdz. 5).
- **Na płytce niesprawdzone (UNVERIFIED_HARDWARE):** HIL-35, wymagany od 0.6.0.

## Sesja 32 — czujnik ciśnienia 4–20 mA (2026-12-19, gałąź `feature/pressure-sensor`, firmware 0.6.0-rc.3)

- Właściciel podłączył moduł 25821 („V3”, wersja zwykła) i czujnik 0–16 bar: moduł wykryty, 3,98 mA bez ciśnienia.
  Podłączenie i opis egzemplarza: `HARDWARE.md`.
- **Rdzeń:** `gc::read_sensor` przelicza prąd na milibary i rozróżnia przerwę, koniec zakresu, zły zakres wejścia i brak
  modułu (ADR-054). Sekcja konfiguracji `sensors`, zmiana tylko z sesji hasła; `sensors` w `GET status` i `GET rs485`.
  W module nadal nic nie jest zapisywane.
- **Panel:** karta „Czujniki” w zakładce RS485 (dodawanie, zakres, „Ustaw zero”) i ciśnienie na pulpicie.
- **Testy:** `gc_tests` 242 przypadki ×3 (+7, w tym ASan+UBSan i TSan), symulacje awarii i E2E MQTT PASS, pytest 87, E2E
  serwera PASS, vitest 43, lint i CSP PASS, firmware 0 ostrzeżeń. Obraz sterownika 1 279 040 B (+6 256 B, 59 % slotu
  wolne). Symulator przez REST i w przeglądarce: wszystkie stany, dodanie, usunięcie i wyzerowanie czujnika, bez
  przewijania w poziomie przy 320, 390 i 768 px, bez błędów w konsoli.
- **Na płytce (UNVERIFIED_HARDWARE):** właściciel wgrał lokalny build 0.6.0-rc.3 i nabił ciśnienie w zamkniętej rurze:
  1,61 bar przy 1,6 bar na manometrze pompki (`HARDWARE_VALIDATION.md`, rozdz. 5). Nowy HIL-36, wymagany od 0.6.0, w toku.

## Sesja 33 — ciśnienie w serwerze, kopiowanie diagnostyki, adresy modułów (2026-12-19, gałąź `feature/pressure-sensor`, serwer 0.6.0-rc.1, firmware 0.6.0-rc.4)

- Prośby właściciela: przycisk kopiujący całą diagnostykę oraz ciśnienie w serwerze, z historią i wykresami.
- **Firmware:** „Skopiuj wszystko” w System → Diagnostyka; nadawanie wolnych adresów modułom RS485 przy dodawaniu (prośba
  właściciela, ADR-056): `Rs485Manager::request_assign`, `POST rs485/assign`, w panelu „Dodaj” i „Nadaj wolny adres”.
  Silnik podlewania bez zmian.
- **Serwer (ADR-055):** odczyt z `GET status` co 5 s dla sterowników z czujnikami, tabela `sensor_minutes` (schemat 3), API
  historii, ciśnienie na pulpicie i zakładka „Czujniki” z wykresem i zestawieniem według sekcji.
- **Na płytce:** diagnostyka 0.6.0-rc.3 z modułem bez błędów, 379 z 379 zapytań (`HARDWARE_VALIDATION.md`, rozdz. 5).
- **Testy:** `gc_tests` 245 przypadków ×3 (+3), symulacje awarii i E2E MQTT PASS, pytest 93 (+6), E2E serwera PASS
  (z czujnikiem), vitest 46 (+3), lint i CSP PASS, firmware 0 ostrzeżeń. Obraz sterownika 1 283 568 B (+4 528 B, 59 %
  slotu wolne). W przeglądarce: wykres i tabela na telefonie i komputerze, jasny i ciemny; kopiowanie z API schowka i bez
  niego; przeniesienie modułu z czujnikiem z adresu 1 na 2 i dodanie drugiego nowego pod adresem 3.
- **Na płytce (UNVERIFIED_HARDWARE do zamknięcia HIL-34 i HIL-36):** moduł właściciela przeniesiony z adresu 1 na 2 razem
  z czujnikiem. Serwer domowy przebudowany (zgoda właściciela, wcześniej kopia bazy), zapisuje ciśnienie ze sterownika.

## Sesja 34 — dowolny liniowy czujnik 4–20 mA (2026-12-19, gałąź `feat/linear-4-20ma-sensors`, firmware 0.6.0-rc.5, serwer 0.6.0-rc.2)

- Zadanie właściciela: sondy gleby i dowolny przetwornik liniowy ze skalą z karty katalogowej, bez kompilacji firmware, a obecny
  czujnik ciśnienia bez ponownej konfiguracji. Decyzje: ADR-057.
- **Rdzeń:** jedno przeliczanie i tabela profili, `SensorMonitor` (wygładzanie, alarmy) w zadaniu magistrali, nowe stany, ochrona
  przed starszym klientem, odmowa zapisu konfiguracji ponad 24 KB, MQTT i discovery ze sprzątaniem po restarcie.
- **Panel i serwer:** formularz z podglądem skali i przypisaniem sekcji; w serwerze edycja, wykresy w jednostce czujnika, osobne serie
  po zmianie rodzaju lub jednostki, baza w schemacie 4. Token API może zmieniać `sensors`, `rs485` nadal nie.
- **Testy:** zachowanie ciśnienia z 0.6.0-rc.4 opisane testami przed zmianą kodu i zachowane. `gc_tests` 269 przypadków ×3 (+24, w tym
  ASan+UBSan i TSan), symulacje awarii, E2E MQTT, nowe E2E czujników i E2E serwera PASS, pytest 98 (+5), vitest 51 (+5), lint i CSP
  PASS, firmware 0 ostrzeżeń. W przeglądarce: dodanie czujnika w panelu i w serwerze, odmowa błędnej skali, stany, 390 px bez
  przewijania w poziomie.
- **Zasoby:** obraz sterownika 1 306 848 B (+23 280 B względem 0.6.0-rc.4, 58 % slotu wolne). Z 16 czujnikami o najdłuższych
  ustawieniach: pełna konfiguracja płytki 20,7 KB z 24 KB, `GET status` 5,5 KB, `GET rs485` 3,7 KB (symulator). Zajętość stosu zadania
  magistrali oszacowana z kompilatora (ok. 0,6 KB z 4 KB, bez bibliotek); pomiar na płytce w HIL-37.
- **Na płytce (UNVERIFIED_HARDWARE do zamknięcia HIL-37, wymaganego od 0.6.0):** właściciel wgrał 0.6.0-rc.5, punkty 1–4, 6, 7 i 9
  pass. Stos zadania magistrali: najmniej 2524 B wolne z 4096. Zostają próby z przewodami i HA. Serwer domowy działa na 0.6.0-rc.2.
  Bez pomiaru: zachowanie modułu w zakresie 4–20 mA
  poniżej 4 mA, prawdziwe przetworniki inne niż ciśnienia, encje w prawdziwym Home Assistant.

## Sesja 35 — wybierak godziny w programach (2026-12-19, gałąź `fix/panel-start-time-picker`, firmware 0.6.0-rc.6)

- Prośba właściciela: godziny startu w panelu sterownika bez wpisywania dwukropka. Każda godzina ma własne pole `type="time"`,
  przycisk usuwania i „Dodaj godzinę”, tak jak w serwerze. Zmiana tylko w `web/`, bez zmian w rdzeniu, API i konfiguracji.
- **Przeglądarka (Chromium, symulator):** wybór z listy, wpisanie cyfr bez dwukropka, wyczyszczenie pola, usuwanie, limit 8, zapis
  i ponowne wczytanie, 390 i 320 px bez przewijania w poziomie, jasny i ciemny. Na płytce niesprawdzone.
- Dokumentacja: pomiar 3,45 V na gnieździe baterii RTC i wniosek, jakie ogniwo pasuje (`HARDWARE.md`).

## Sesja 36 — audyt projektu i poprawki, etap 1: serwer (2026-12-21, gałąź `fix/server-alarms-stop`, serwer 0.6.0-rc.3)

Audyt całego projektu: 42 ustalenia (12 firmware i panel, 30 serwer) i plan w 7 etapach,
[AUDIT_0.6.0-rc.6.md](AUDIT_0.6.0-rc.6.md). Właściciel zatwierdził etapy 1 i 2.

**Zrobione (etap 1):** STOP bez warunku świeżego stanu, powiadomienia o alarmach po restarcie sterownika, pętle nadzoru odporne na
błąd bazy (`/api/health` → 503), alarm offline po restarcie serwera i po jednej zgubionej odpowiedzi, wynik polecenia bez PUBACK,
limit rozmiaru żądania dla `/api/firmware/import`, brak adresów webhooków w logu, osobne potwierdzenie starszego firmware (ADR-058).
Szczegóły: [server/CHANGELOG.md](../server/CHANGELOG.md).

**Testy:** 22 nowe przypadki (`test_audit_c.py`, `test_audit_c_limits.py`); 21 z nich uruchomiono na kodzie sprzed poprawek i żaden
nie przeszedł (22. sprawdza nowe zachowanie: spóźniona odpowiedź sprzed restartu). Na nowym kodzie: pytest 120, vitest 53, E2E serwera
z symulatorem i brokerem testowym PASS. W przeglądarce, na dwóch symulatorach: „STOP wszystkie” przy jednym zawieszonym sterowniku
i próba wysłania starszej wersji.

**Wdrożone:** PR #62 scalony (`5f09c68`), serwer domowy przebudowany do 0.6.0-rc.3 z `master` (`cf9fd89`) 2026-12-21, wcześniej kopia bazy
(`gcserver-before-0.6.0-rc.3.sqlite` w wolumenie) i obraz do powrotu. Po starcie: `healthy`, MQTT połączone, dane bez zmian (3340 zdarzeń,
566 podlewań), bez błędów i bez adresów żądań w logu. Wydania `server-v0.6.0-rc.3` nie ma. Nie sprawdzone na prawdziwym sterowniku: STOP
przy starym stanie i alarm po jego restarcie.

### Etap 2: firmware i panel (gałąź `fix/firmware-trial-and-panel`, firmware 0.6.0-rc.6)

**Zrobione:** F-1…F-10 i F-12 z raportu. Nową wersję zatwierdza tylko pełna kontrola po 60 s, a podlewanie w tym czasie jej nie cofa
(ADR-059). Panel nie nadpisuje po cichu zmian zrobionych gdzie indziej. Reszta w [CHANGELOG.md](../CHANGELOG.md). Nowy HIL-38, wymagany
od 0.6.0. F-11 (stare encje Home Assistant) zostaje na etap 6.

**Testy:** 10 nowych przypadków w `tests/test_audit_c.cpp`: 7 nie przechodziło przed poprawkami, a F-2 pokazała wcześniej osobna próba.
Nowy `tests/js/check_panel_texts.mjs` w etapie `js` pilnuje tekstów panelu. Panel sprawdzony w przeglądarce na dwóch symulatorach
(konflikt zapisu, nieudane wczytanie, strefa czasowa, przyciski, import 28 KB, moduł RS485 przy niezapisanych zmianach, tekst alarmu).

**Wyniki:** `gc_tests` 279/279 w trzech wariantach (zwykły, ASan+UBSan, TSan); symulacje awarii, E2E MQTT, czujników i serwera PASS;
`scripts/lint.sh` PASS (sumy akcji CI bez `GH_TOKEN` sprawdzone tylko co do formatu). Kompilacja ESP32-S3 obu obrazów bez błędów, obraz
sterownika 1 308 016 B, 58 % partycji wolne.

PR #63 scalony (`cf9fd89`), pre-release `v0.6.0-rc.6` niewydany.

**Nie sprawdzone (UNVERIFIED_HARDWARE):** nic na płytce. F-1 potwierdza tylko kod i kompilacja, powrót do poprzedniej wersji pokaże HIL-38.

### Etapy 3–6 (gałąź `fix/server-audit-stages-3-6`, serwer 0.6.0-rc.4, firmware 0.6.0-rc.7)

**Zrobione:** pozostałe ustalenia serwera (S-8…S-10, S-12…S-15, S-17, S-19…S-30), ADR-060, oraz F-11 w firmware. Lista zmian:
[server/CHANGELOG.md](../server/CHANGELOG.md) i [CHANGELOG.md](../CHANGELOG.md).

**Testy:** 40 nowych przypadków pytest (`test_audit_c_drafts.py`, `test_audit_c_feed.py`), 2 w `gc_tests`, 3 w vitest i rozszerzony test
czujników z brokerem. Z 39 przypadków pytest uruchomionych na kodzie sprzed poprawek nie przeszło 38; jeden pilnuje dotychczasowego
zachowania. S-10 na prawdziwym Mosquitto 2.0.23 w jednorazowym kontenerze bez sieci: stare reguły odrzucały encje czujników,
nowe je przepuszczają i nadal nie pozwalają pisać do cudzych. W przeglądarce: błąd sieci w każdym widoku, karta otwarta przed
aktualizacją serwera, zmiana w panelu sterownika w trakcie edycji, przeniesienie i zastosowanie projektu, widok telefonu.

**Wyniki:** pytest 160, vitest 56, `gc_tests` 281/281 w trzech wariantach (zwykły, ASan+UBSan, TSan), symulacje awarii, E2E MQTT, czujników i
serwera PASS, `scripts/lint.sh` PASS. Kompilacja obu obrazów ESP32-S3 bez błędów.

**Wdrożone:** PR #64 scalony (`6456c81`), serwer domowy przebudowany do 0.6.0-rc.4 z `master` 2026-12-21, wcześniej kopia bazy
(`gcserver-before-0.6.0-rc.4.sqlite` w wolumenie) i obraz do powrotu. Po starcie: `healthy`, MQTT połączone, schemat 4, dane bez zmian
(3340 zdarzeń, 566 podlewań), odczyty czujnika na bieżąco, bez błędów w logu.

**Na płytce (2026-12-21):** 0.6.0-rc.7 wgrane z panelu, HIL-38 pass
([HARDWARE_VALIDATION.md](HARDWARE_VALIDATION.md), rozdz. 5).

**Nie sprawdzone:** na serwerze domowym nie wywoływano awarii: STOP przy
nieaktualnym stanie, konflikt projektu i wynik aktualizacji firmware sprawdzono tylko z symulatorem i w testach.

**Dalej:** reszta HIL-34 i 37 na 0.6.0-rc.7, wydania
pre-release, potem etap 7 (stabilna 0.6.0).

## Sesja 37 — wyświetlacz OLED (2026-12-22, gałąź `feature/oled-display`, firmware 0.6.0-rc.9)

**Zrobione (ADR-061):** sterownik SH1106/SSD1306 na osobnej magistrali I2C (GPIO1, GPIO2), 16 ekranów PL/EN, wybór i pierwszeństwo ekranów,
wygaszanie i budzenie, przyciemnianie nocne, przerwa po błędach, sekcja `display` w konfiguracji, REST, podstrona Konfiguracja →
Wyświetlacz z podglądem na żywo, symulator, polecenie `oled` w obrazie commissioning, HIL-39. Gałąź zawiera też szybsze logowanie
z rc.8 (PR #67, niescalony).

**Testy:** 301 przypadków (18 nowych) zwykle, pod ASan+UBSan i TSan; symulacje awarii, MQTT E2E i lint PASS. W symulatorze: odłączenie
i powrót wyświetlacza. Panel w przeglądarce (1200 i 390 px) bez błędów w konsoli i bez przewijania w bok.

**Nie sprawdzone:** nic na płytce. Sekwencja startowa SH1106 (przetwornica `AD 8B`), przesunięcie o 2 kolumny, opis listwy pinów, zwarcia
na kablu i pamięć przy dłuższej pracy: HIL-39.

**Dalej:** odczyt pamięci rc.7 przed wgraniem (wgranie restartuje sterownik), potem HIL-39 od punktu 1.

## Sesja 38 — czytelne błędy zapisu konfiguracji (2026-12-22, gałąź `feature/config-error-details`, firmware 0.6.0-rc.10)

**Zrobione:** panel sterownika wiąże ścieżkę błędu z polem formularza: nazwa pola, wpisana wartość i dozwolony zakres, czerwona ramka z opisem,
link z listy do pola (Konfiguracja i RS485). Zmiana tylko w `web/`; API i walidacja w firmware bez zmian. Nazwy pól i zakresy do tekstów są
w tabeli `FIELDS` w `web/app.js`: przy zmianie zakresu w `config.cpp` trzeba ją poprawić. Gałąź wychodzi od `master`, bez wyświetlacza.

**Testy:** symulator w przeglądarce, 1280 i 390 px: 17 różnych błędów, przejście do pola, usunięcie sekcji z błędem, zapis po poprawce;
bez błędów skryptu i bez przewijania w bok. Na płytce niesprawdzone.

**Znane:** wyczyszczone pole liczbowe nieobowiązkowe firmware przyjmuje bez błędu i wstawia wartość domyślną.

**Połączenie (0.6.0-rc.11):** gałąź `feature/oled-login-config-errors` łączy szybsze logowanie (rc.8, PR #67), wyświetlacz OLED (rc.9)
i czytelne błędy (rc.10); tabela `FIELDS` ma też pola `display.*`. To ta wersja jest do wgrania na płytkę.

## Dokumentacja wyświetlacza i obudowa (2026-12-22, gałąź `docs/rc7-day-diagnostics`)
- Nowa instrukcja [OLED.md](OLED.md): podłączenie ze schematem, ustawienia, wszystkie 17 ekranów, wygaszanie, usterki, obudowa. Odnośniki w
  README, `docs/README.md`, `HARDWARE.md` i `CHANGELOG.md`.
- Obrazy ekranów rysuje kod firmware: `simulator/oled_screens.cpp` (cel `gc_oled_screens`) i `scripts/gen_oled_images.py`. Ustawienia panelu
  z symulatora. Obudowa: render i wymiary z pliku STL właściciela (`stl/`); siatka zamknięta, dwie części.
- **Obudowa wydrukowana i pasuje** do modułu 1,3″ SH1106 (właściciel, zdjęcie, 2026-12-22). Nie sprawdzone: trzymanie na szynie DIN.
- **Pochodzenie pliku STL:** wygenerowany przez Claude dla właściciela (informacja właściciela, 2026-12-22), bez cudzego projektu. Objęty
  licencją repozytorium, Apache-2.0 (`REUSE.toml`).
- **Znalezione:** ekran „Sekcje 1–8” ma wyróżnienie podlewanej sekcji, które nigdy się nie pokaże, bo ekrany w spoczynku znikają na czas
  podlewania. Bez wpływu na działanie, do decyzji.

## Sesja 39 — przygotowanie wydania 0.6.0 (2026-12-26, gałąź `release/0.6.0`, firmware 0.6.0, serwer 0.6.0)
- **Decyzja właściciela:** wszystkie testy HIL zamknięte, wydanie 2026-12-27. HIL-34 i HIL-37 bez prób z przewodami, zasilaniem modułu i drugim
  czujnikiem (ADR-062); niewykonane punkty są w tabeli HIL, raporcie i changelogu.
- Kod bez zmian od `v0.6.0-rc.11` i `server-v0.6.0-rc.4`; nowe są tylko numery wersji, dokumentacja i status sprzętu.
- **Status sprzętu (ADR-051):** raport [`hil-reports/0.6.0-rc.11.json`](hil-reports/0.6.0-rc.11.json) daje w obrazie 0.6.0 `HIL_VALIDATED`.
- **Na płytce rc.11:** 74 h 50 min bez restartu, potem dwie przerwy, po drugiej `brownout`
  ([HARDWARE_VALIDATION.md](HARDWARE_VALIDATION.md), rozdz. 5). Przyczyna: za niski limit prądu
  ustawiony na zasilaczu właściciela, nie sterownik.
- **Symulator:** STOP w trakcie wyszukiwania modułów RS485, 5 z 5 prób zgodnie z oczekiwaniem.
- **Testy (2026-12-26, tryb ścisły):** `gc_tests` 301/301 zwykle, pod ASan+UBSan i TSan; symulacje awarii, MQTT i czujniki E2E PASS; pytest 160;
  UI serwera 56; lint dokumentów i Pythona PASS. E2E serwera: pierwszy przebieg z jednym błędem w teście, a nie w serwerze (historia czujnika na
  granicy 5-minutowego przedziału, test sprawdzał tylko ostatni); po poprawce testu PASS.
- **Build ESP32-S3:** oba obrazy, 0 ostrzeżeń, `dist/0.6.0` z czystego commita `3a218fe`; w obrazie sterownika `HIL_VALIDATED` i raport 0.6.0-rc.11.
  Lokalny build służy tylko do kontroli, na płytkę idzie obraz z wydania.
- **Dalej (2026-12-27):** PR i scalenie, tagi `v0.6.0` i `server-v0.6.0`, obraz 0.6.0 z wydania na płytkę, krótkie sprawdzenie i diagnostyka, raport
  `docs/hil-reports/0.6.0.json`, Promote, potem README i nagłówki dokumentów na 0.6.0 jako stabilną, serwer domowy.
- **Po wydaniu:** 5 PR-ów Dependabota (#70–#74), CI zielone.

## Sesja 40 — wydanie 0.6.0 (2026-12-27, gałąź `docs/hil-report-0.6.0`)
- PR #75 scalony (`18c7244`), CI na `master` zielone. `server-v0.6.0` opublikowany (wydanie zwykłe), `v0.6.0` opublikowany jako pre-release;
  sumy i atestacje poprawne, oba obrazy firmware bajtowo identyczne z lokalnym buildem, strona instalatora przebudowana.
- **Serwer domowy:** przebudowany do 0.6.0 za zgodą właściciela; `healthy`, MQTT połączone, schemat bazy bez zmian (4).
- **Obraz 0.6.0 na płytce:** aktualizacja z serwera przy połączonym MQTT, sekcja ze STOP, program z harmonogramu, diagnostyka bez błędów
  ([HARDWARE_VALIDATION.md](HARDWARE_VALIDATION.md), rozdz. 5). Raport [`hil-reports/0.6.0.json`](hil-reports/0.6.0.json), bramka na plikach
  wydania zaliczona.
- PR #76 scalony (`ab707ae`), **Promote zatwierdzony przez właściciela: `v0.6.0` jest wydaniem stabilnym i *Latest***. Notatki wydania mają
  dopisane ograniczenie z ADR-050 i punkty niesprawdzone na płytce (ADR-062). README i dokumenty wskazują 0.6.0 jako stabilną.
- **Zależności po wydaniu (gałąź `chore/deps-2026-12-27`, serwer 0.6.1-rc.1):** cztery aktualizacje interfejsu w jednym PR, bo zmieniają ten sam plik
  blokady; jego treść jest sumą zmian z PR-ów #70–#73. `tsc`, vitest i build PASS, podpisy pakietów npm poprawne, `npm audit` 0 podatności.
- **Diagnostyka po 21 h 34 min pracy 0.6.0:** bez restartu, alarmów i błędów, pięć programów `completed`, `internal_min_free` 45 836 B bez
  zmian od 9. minuty ([HARDWARE_VALIDATION.md](HARDWARE_VALIDATION.md), rozdz. 5).
- **Dalej:** próby z przewodami i zasilaniem modułu RS485 przy docelowej instalacji (ADR-062).

## Sesja 41 — przepływomierz impulsowy, etap 1 (2026-12-31, gałąź `feature/flow-sensor`, firmware 0.7.0-rc.1, serwer 0.6.1-rc.2)
- **Prośba właściciela:** uruchomić obsługę czujnika YF-B10, zanim trafi do rury; turbinka obraca się od dmuchania. Decyzje: ADR-063.
- **Rdzeń:** `gc::FlowMeter` (`flow.cpp`), sekcja `config.flow`, `status.flow`, `POST flow/measure` i `POST flow/reset`, `B/flow/state` i dwie encje HA.
  Wejście przepływomierza jest dla silnika wyłączone, więc impulsy nie trafiają do historii.
- **Urządzenie:** `PulseCounter` na układzie PCNT, odczyt co 500 ms w zadaniu serwisowym, bez nowego zadania. Commissioning: `pulses <DI> [s]`.
- **Panel:** karta na pulpicie, ustawienia i kalibracja w Konfiguracja → Wejścia; sprawdzone w przeglądarce przy 1280 i 390 px.
- **Znalezione przy okazji i poprawione (błąd sprzed tej sesji):** test E2E czujników raz nie przeszedł pod obciążeniem. Zerwanie połączenia MQTT
  w trakcie kasowania sekcji, programu lub czujnika zostawiało na brokerze osierocony stan. Encja, po której sterownik rozpoznaje pozostałości, jest
  teraz kasowana jako ostatnia; test przerywa połączenie po każdej kolejnej wiadomości.
- **Testy (tryb ścisły):** `gc_tests` 316/316 zwykle, pod ASan+UBSan i TSan; symulacje awarii, E2E MQTT, czujników i serwera PASS; pytest 160;
  UI serwera 56; lint PASS.
- **Build ESP32-S3:** oba obrazy, 0 ostrzeżeń. Obraz sterownika ok. 1,38 MB (+18 KB względem 0.6.0, 56 % slotu wolne).
- **Na płytce (2026-12-31, właściciel):** czujnik działa z 5 V, odczyt przy dmuchaniu, podlewanie i suma po restarcie w porządku. Znalezione przy
  podłączaniu: DGND wejść nie jest połączone z minusem zasilacza ([HARDWARE.md](HARDWARE.md)).
- **Niesprawdzone na płytce:** dokładność i kalibracja z wodą, częstotliwości bliskie 400 Hz, punkty 1, 2, 5 i 7. HIL-40 w toku,
  obraz ma status `UNVERIFIED_HARDWARE`.
- **Nie zaimplementowane (etap 2):** alarmy przepływu, litry na sekcję i program, serwer, ekran OLED.
- **Zasilanie czujnika (decyzja właściciela):** 5 V z osobnego, izolowanego źródła. Instrukcja z pięcioma rysunkami i zrzutami panelu:
  [FLOW_METER.md](FLOW_METER.md); rysunki tworzy `scripts/gen_wiring_images.py`. Podłączenie z osobnym źródłem nie było jeszcze wykonane.
- **Zasada właściciela od 2026-12-31:** każdy nowy sprzęt dostaje osobną instrukcję podłączenia z rysunkami i schematem (skill `gc-firmware-feature`).
- **PR #80** otwarty, CI zielone dla `70a07c4`; scalenie i pre-release po zgodzie właściciela.
- **Dalej:** reszta HIL-40.

## Sesja 42 — rysunki podłączenia i działania (2026-12-31, gałąź `docs/diagrams`, tylko dokumentacja)
- **Prośba właściciela:** przejrzeć całe repozytorium i przygotować grafiki, które ułatwią podłączenie i zrozumienie działania.
- **Podłączenie:** nowa instrukcja [WIRING.md](WIRING.md) i 8 rysunków w `images/wiring/`: całość, zaciski, zasilanie i sieć, elektrozawory (rysunek
  i schemat), przyciski, RS485, czujnik 4–20 mA.
- **Działanie:** nowy przewodnik [HOW_IT_WORKS.md](HOW_IT_WORKS.md) i 17 rysunków w `images/how/`. Te same rysunki są w README, SAFETY, HARDWARE, SERVER,
  MQTT, PROTOCOL, API, ARCHITECTURE, CI_CD, DEPLOYMENT i FIRST_FLASH.
- **Skrypty:** `scripts/gen_wiring_images.py`, `scripts/gen_concept_images.py`, wspólne elementy w `scripts/svgdraw.py`. Rysunki przepływomierza bez zmian.
- **Poprawione w dokumentacji po porównaniu z kodem:** ręczny start sekcji działa też w trybie automatycznym (MQTT.md i PROTOCOL.md podawały tylko
  manual i service); sekcja `flow` na liście ustawień zmienianych tylko w panelu (PROTOCOL.md).
- **Sprawdzone:** każdy rysunek obejrzany w przeglądarce, automatyczna kontrola napisów (poza rysunkiem, na innym napisie, na przewodzie), odnośniki, lint.
- **Niesprawdzone na płytce, zaznaczone na rysunkach:** elektrozawory i woda, dwa moduły RS485 naraz. Kolejność styków NO, COM, NC odczytano z nadruku
  na obudowie producenta; przed podłączeniem zaworów trzeba ją sprawdzić miernikiem.
