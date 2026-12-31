# CI/CD — GitHub Actions

Pipeline wywołuje **te same skrypty co praca lokalna**. Każdy krok CI da się powtórzyć bez GitHuba
(rozdz. 6). Zasady nadrzędne:

- **Żadne wydanie firmware nie staje się stabilne automatycznie.** Każde wydanie z tagu `vX.Y.Z` jest *pre-release*
  `UNVERIFIED_HARDWARE`. Wersję stabilną ustawia wyłącznie ręczny workflow po raporcie HIL (rozdz. 4).
- **Serwer i firmware mają osobne wersje i wydania** (ADR-038): firmware — główny `VERSION`, tagi `vX.Y.Z`;
  serwer — `server/VERSION`, tagi `server-vX.Y.Z`, bez bramki HIL (rozdz. 4.2).
- **Brak automatycznego wdrożenia.** Pipeline nie łączy się z żadnym serwerem. Obraz w GHCR nie ma tagu
  `latest`, więc nic (np. Watchtower) nie zaktualizuje działającej instalacji samo.
- **Brak sekretów w pipeline.** Używany jest tylko krótkotrwały `GITHUB_TOKEN` z minimalnymi uprawnieniami
  nadanymi osobno każdemu jobowi (`permissions: {}` na poziomie workflow), z `persist-credentials: false`.
  Repozytorium nie potrzebuje żadnych sekretów.

## 1. Workflowy

| Plik | Wyzwalacz | Co robi | Uprawnienia zapisu |
|---|---|---|---|
| `ci.yml` | PR, push do `master` i `feature/**`, ręcznie | testy, build, analiza, skany; `ci-ok`; publikacja obrazu po merge'u do `master` | tylko job `publish-image`: `packages`, `id-token`, `attestations` |
| `codeql.yml` | PR, push do `master`, co tydzień | CodeQL: C/C++, Python, JS/TS, workflowy | `security-events` |
| `security.yml` | codziennie, push do `master`, ręcznie | sekrety w całej historii, podatności we wszystkich plikach blokad | — |
| `release.yml` | tag `vX.Y.Z[-pre]`, ręcznie (istniejący tag) | firmware: pełne testy → build → paczki → atestacje → *pre-release* → strona instalatora | `contents` (wydanie), `id-token`, `attestations` |
| `release-server.yml` | tag `server-vX.Y.Z[-pre]`, ręcznie (istniejący tag) | serwer: testy serwera → obraz (test dymny, skan) → GHCR + atestacja → paczka → wydanie | `contents` (wydanie), `packages`, `id-token`, `attestations` |
| `pages.yml` | wywoływany przez release/promote, ręcznie | instalator ESP Web Tools na GitHub Pages | `pages`, `id-token` |
| `promote-release.yml` | tylko ręcznie, z `master` | bramka HIL → oznaczenie wydania jako stabilnego | `contents` |
| `dependabot.yml` | co tydzień | PR-y z aktualizacjami akcji, npm i obrazów bazowych (7 dni karencji) | — |

### Joby `ci.yml` i wyzwalanie według ścieżek

`scripts/ci/changed_areas.py` przypisuje zmienione pliki do obszarów. Job uruchamia się tylko wtedy,
gdy zmiana dotyczy jego obszaru. Zmiana samego pipeline'u (`.github/`, `scripts/ci/`, skrypty
setup/test/lint, `tools/ci`, `tools/host`) uruchamia wszystko.

| Job | Obszar | Polecenie |
|---|---|---|
| Host tests (debug / asan-ubsan / tsan) | `host` | `scripts/test.sh --only unit,js,fault` / `--only asan` / `--only tsan` |
| MQTT integration (isolated broker) | `mqtt` | `scripts/test.sh --only mqtt,server-e2e` (amqtt na 127.0.0.1, uruchamiany przez testy) |
| Server backend | `server` | `scripts/test.sh --only server` (pytest) |
| Server UI | `frontend` | `scripts/test.sh --only frontend` (tsc + vitest) + `npm run build` |
| Firmware build | `firmware` | `scripts/setup-toolchain.sh` + `scripts/build.sh` (controller + commissioning), artefakt `dist/` na 14 dni |
| Static analysis | zawsze | `scripts/lint.sh` |
| Secret scan | zawsze | `scripts/security-scan.sh secrets <zakres commitów>` |
| Dependency vulnerabilities | `deps` | `scripts/security-scan.sh deps` |
| Dependency review | PR | `actions/dependency-review-action` (blokuje nowe zależności z podatnościami `high`+) |
| Docker images | `docker` | build obrazów serwera i symulatora, `scripts/ci/docker_smoke.sh`, `scripts/security-scan.sh image` |
| Installer site | `installer` | `scripts/build_installer.py` (bez wydań — kontrola budowy i integralności ESP Web Tools) |
| **ci-ok** | zawsze | sukces, gdy żaden job nie zakończył się błędem (pominięte = OK) — **jedyny wymagany status** |
| Publish server image | push do `master` + obszar `docker` + `ci-ok` | GHCR `edge` i `sha-<commit>`, SBOM, atestacja pochodzenia |

## 2. Testy i analiza

- **Firmware (host):** `gc_tests` w trzech wariantach — Debug, ASan+UBSan, TSan. W CI kompilator to GCC 14,
  ta sama wersja główna co na stacji deweloperskiej. Do tego symulacje awarii i składnia JS panelu.
  Na runnerze job TSan ustawia `vm.mmap_rnd_bits=28` (wymaganie TSan na jądrach Ubuntu 24.04; dotyczy
  wyłącznie jednorazowej maszyny GitHuba).
- **Integracja MQTT:** `tests/integration/test_mqtt_sim.py` i `test_server_sim.py` — symulatory, testowy broker
  amqtt i serwer, wszystko na 127.0.0.1. Testy obejmują awarie brokera, serwera i sterownika.
- **Backend:** pytest. **Frontend:** `tsc --noEmit`, vitest (i18n — każdy kod błędu backendu ma tłumaczenie PL/EN,
  formatowanie, klient API: CSRF, 401, kody błędów).
- **Analiza statyczna (`scripts/lint.sh`):**
  - Python: ruff (`ruff.toml`) — reguły błędów i bezpieczeństwa (pyflakes, bugbear, async, bandit), bez stylu;
  - shell: shellcheck;
  - C++: clang-tidy (`.clang-tidy`) dla rdzenia i symulatora — `clang-analyzer-*` i `bugprone-*`, ostrzeżenia
    traktowane jako błędy. Wyłączone są trzy hałaśliwe checki: zamiana parametrów, bitowe operacje na liczbach
    ze znakiem, poszerzanie małych iloczynów. Dały wyłącznie fałszywe alarmy;
  - workflowy: actionlint, zizmor (`.github/zizmor.yml`; w CI także audyty online),
    `scripts/ci/verify_action_pins.py`;
  - compose: `docker compose config` (profile, nakładka Traefik, compose z paczki instalacyjnej);
  - dokumentacja: odnośniki względne i kotwice nagłówków w plikach Markdown (`scripts/ci/check_md_links.py`).
- **CodeQL** (`security-extended`): wyniki w zakładce Security repozytorium.

## 3. Bezpieczeństwo łańcucha dostaw

- **Akcje przypięte do pełnych SHA** z komentarzem wersji. `verify_action_pins.py` (z `GH_TOKEN`) sprawdza dla
  każdej akcji trzy rzeczy: tag wskazuje dokładnie ten commit, podpis commita jest zweryfikowany przez GitHub,
  commit należy do domyślnej gałęzi repozytorium akcji. Używane są tylko akcje `actions/*`, `docker/*` i
  `github/codeql-action` — każda ma podpisany commit na gałęzi głównej (stan 2026-12-11, 16 akcji).
- **Narzędzia:** pakiety Pythona z hashami (`tools/ci/requirements.lock`, `tools/host/requirements.lock`,
  `pip --require-hashes`). Binaria (actionlint, gitleaks, osv-scanner) pobierane są z wydań GitHub i
  weryfikowane SHA-256 z `tools/ci/tools.sha256`. ESP Web Tools: tarball npm weryfikowany SHA-512
  z `installer/vendor.lock`. Instalacje npm zawsze z `--ignore-scripts`.
- **Sekrety:** gitleaks — w PR i pushu zakres nowych commitów, codziennie cała historia; wyniki redagowane.
  Zalecane: włączyć w ustawieniach repozytorium *Secret scanning* i *Push protection* (bezpłatne dla
  publicznych repozytoriów).
- **Podatności:** osv-scanner dla wszystkich plików blokad (pip, npm). Obraz serwera jest skanowany w całości,
  ale blokuje tylko podatności *High/Critical* (CVSS ≥ 7), które mają poprawkę w wydaniu dystrybucji obrazu
  (`scripts/ci/osv_image_gate.py`). Reszta jest raportowana. Obraz instaluje aktualizacje bezpieczeństwa
  Debiana (`apt-get upgrade` w `server/Dockerfile`), a obraz serwera w CI powstaje bez cache warstw.
- **Cache:** pip, npm (setup-python/setup-node), toolchain ESP-IDF (`.toolchain`, klucz: wersja IDF + hash
  `setup-toolchain.sh`; bez archiwów instalacyjnych), warstwy obrazu symulatora (gha). **Wydania i publikacja
  obrazów nie korzystają z żadnego cache** (ochrona przed zatruciem cache). Release instaluje toolchain od nowa.
- **Pochodzenie:** atestacje build provenance (Sigstore) dla plików wydania i obrazów, plus SBOM i provenance
  BuildKit w obrazie. Weryfikacja: `gh attestation verify <plik> --repo bgga/GardenControl`
  lub `gh attestation verify oci://ghcr.io/bgga/gardencontrol-server:<wersja> --repo bgga/GardenControl`.

## 4. Wydania
![Firmware: PR, tag, pre-release, testy na płytce, stabilne. Serwer: PR, tag, obraz, wydanie](images/how/release.svg)

Firmware i serwer mają osobne wersje, tagi, workflowy i changelogi (ADR-038). Wydania `v0.2.0`…`v0.4.3` są
łączone (zawierają też paczkę serwera); od wersji serwera 0.5.0 serwer wydaje się osobno.

| | Firmware | Serwer |
|---|---|---|
| Wersja | `VERSION` | `server/VERSION` |
| Tag | `vX.Y.Z[-pre]` | `server-vX.Y.Z[-pre]` |
| Workflow | `release.yml` | `release-server.yml` |
| Zmiany | `CHANGELOG.md` | `server/CHANGELOG.md` |
| Bramka | raport HIL + Promote | testy serwera, test dymny i skan obrazu |
| Wydanie GitHub | zawsze *pre-release*, po Promote *Latest* | zwykłe (z sufiksem: *pre-release*), nigdy *Latest* |

### 4.1. Firmware

1. W gałęzi z kodem gotowym do wydania ustaw `VERSION` (np. `0.3.0`) i zaktualizuj `CHANGELOG.md`.
   Workflow odrzuci tag niezgodny z `VERSION`.
2. `git tag -a v0.3.0 -m "GardenControl Firmware 0.3.0" && git push origin v0.3.0`.
3. `release.yml` wykonuje kolejno:
   1. pełne `scripts/test.sh` w trybie ścisłym;
   2. build firmware na świeżym toolchainie. Manifest musi wskazywać commit tagu i czyste drzewo;
   3. `scripts/package_release.py`;
   4. atestacje;
   5. **pre-release** „GardenControl Firmware X (UNVERIFIED_HARDWARE)” z zasobami:
      - `gardencontrol-firmware-<w>.zip` — cały `dist/<w>`: oba obrazy z bootloaderem, tablicą partycji i `ota_data`,
        `.elf`, `flasher_args.json`, `sdkconfig`, `manifest.json`, `SHA256SUMS`, `FLASHING.md`, licencje;
      - `gardencontrol-controller-<w>.bin` i `gardencontrol-commissioning-<w>.bin`;
      - `gardencontrol-<w>-manifest.json`;
      - `SHA256SUMS` dla wszystkich zasobów;
   6. przebudowa strony instalatora (tylko wydania z tagami `v*`).
4. **Istniejące tagi sprzed pipeline'u** (np. `v0.2.0`, wersja do HIL): Actions → *Release (firmware)* → *Run workflow*,
   pole `tag`. Kod, testy i build pochodzą z tagu, a z gałęzi workflow tylko skrypty pomocnicze
   (`scripts/setup-dev.sh`, `scripts/package_release.py`).
5. **Wersja stabilna po HIL:**
   1. dodaj `docs/hil-reports/<wersja>.json` na `master` (format: `docs/hil-reports/README.md`);
   2. Actions → *Promote release (after HIL)* → tag;
   3. `scripts/ci/check_hil_report.py` sprawdza `PASS` dla testów wymaganych dla wersji (HIL-01…20, od 0.3.0
      także HIL-21…25, od 0.4.0 HIL-26 i HIL-27, od 0.5.0 HIL-28…33, od 0.6.0 HIL-34…39, od 0.7.0 HIL-40; HIL-04 może mieć `ACCEPTED`, a od 0.4.0 HIL-13 nie jest wymagany
      przy obrazach bez Modbus — ADR-035), zgodność wszystkich pobranych plików wydania z `SHA256SUMS`, zgodność testowanych obrazów
      z plikami wydania i z obrazami w paczce zip; workflow weryfikuje też atestację z `release.yml`;
   4. po zatwierdzeniu w środowisku `stable-release` wydanie staje się *Latest*; tytuł traci dopisek
      „(UNVERIFIED_HARDWARE)”, a ostrzeżenie na początku notatek zastępuje informacja o walidacji z odnośnikiem do
      raportu, listą przyjętych ograniczeń i informacją, które obrazy uruchomiono na płytce (pole `board_checked_images`
      raportu; `scripts/ci/promote_notes.py`).

   Zasobów wydania stabilnego nie da się już nadpisać (release.yml odmawia).

### 4.2. Serwer

1. W gałęzi z kodem gotowym do wydania ustaw `server/VERSION` (np. `0.5.0`) i zaktualizuj `server/CHANGELOG.md`.
   Workflow odrzuci tag niezgodny z `server/VERSION`.
2. `git tag -a server-v0.5.0 -m "GardenControl Server 0.5.0" && git push origin server-v0.5.0`.
3. `release-server.yml` wykonuje kolejno:
   1. `scripts/test.sh --only server,server-e2e,frontend` w trybie ścisłym (test E2E z symulatorem zbudowanym
      z kodu sterownika na tym samym tagu);
   2. build obrazu, `scripts/ci/docker_smoke.sh` (wersja z `/api/health` = `server/VERSION`), skan podatności;
   3. obraz `ghcr.io/bgga/gardencontrol-server:0.5.0` (bez tagu `latest`) z atestacją, SBOM i provenance;
   4. `scripts/package_server_release.py`: `gardencontrol-server-<w>.tar.gz` (compose z obrazem z GHCR,
      `.env.example`, konfiguracja Mosquitto, nakładka Traefik, `SERVER.md`, `INSTALL.md`) i `SHA256SUMS`, z atestacją;
   5. wydanie „GardenControl Server X”: bez sufiksu zwykłe, z sufiksem (`0.5.0-rc.1`) *pre-release*; nigdy *Latest*.
4. Opublikowanego (nie *pre-release*) wydania serwera nie da się nadpisać: workflow odmawia już na początku, zanim
   wypchnie obraz. Poprawka = nowa wersja.
5. Promote i raport HIL nie dotyczą serwera. Zgodność ze sterownikami wynika z `proto` i `caps`
   ([PROTOCOL.md](PROTOCOL.md)), nie z numeru wersji.

## 5. Instalator ESP Web Tools (GitHub Pages)

Strona instalatora jest opcjonalna: joby `pages` w *Release (firmware)* i *Promote* działają tylko przy zmiennej repozytorium
`GC_PAGES=true` (Settings → Secrets and variables → Actions → Variables), ustawianej po włączeniu Pages
(rozdz. 7). Bez niej wydanie powstaje bez strony instalatora. Stan 2026-12-13: Pages włączone przez właściciela (źródło GitHub
Actions, `GC_PAGES=true`, w środowisku `github-pages` reguły `master` i tag `v*`).

![Instalator firmware (lokalny podgląd z wydaniem 0.2.0)](images/installer.png)

`scripts/build_installer.py` + `installer/`: statyczna strona PL/EN z ESP Web Tools 10.5.2. Biblioteka jest
dołączona do strony, bez CDN; CSP `script-src 'self'`.

- `pages.yml` pobiera zipy firmware z opublikowanych wydań. Każdy zip sprawdza sumą z `SHA256SUMS` wydania
  i atestacją pochodzenia, a przed skopiowaniem każdy plik porównuje z manifestem.
- Strona generuje manifesty ESP Web Tools z adresami z `flasher_args.json` (0x0, 0x8000, 0x29000, 0x30000).
- Przyciski instalacji są nieaktywne do czasu potwierdzenia, że płytka jest na stole bez zaworów i obciążeń.
  Dla wersji `UNVERIFIED_HARDWARE` trzeba też potwierdzić status. Obraz *controller* wymaga dodatkowo
  potwierdzenia, że bramka commissioning została zaliczona.
- Strona wymaga przeglądarki z Web Serial (Chrome/Edge). Nie wysyła żadnych danych.

## 6. Lokalnie, bez GitHub Actions

```bash
scripts/setup-dev.sh                 # venvy z plików blokad, npm ci, narzędzia (weryfikacja SHA-256)
scripts/test.sh                      # wszystko (jak release); --quick bez ASan/TSan; --only unit,mqtt,...
GC_TEST_STRICT=1 scripts/test.sh     # jak CI: brak warunku wstępnego = błąd, nie pominięcie
scripts/lint.sh                      # analiza statyczna; GH_TOKEN=$(gh auth token) — także weryfikacja przypięć online
scripts/security-scan.sh secrets|deps|image <obraz>
scripts/setup-toolchain.sh && scripts/build.sh                  # firmware -> dist/<wersja>/
python3 scripts/package_release.py --dist dist/<wersja>          # paczka wydania firmware -> release/<wersja>/
python3 scripts/package_server_release.py --image ghcr.io/bgga/gardencontrol-server   # paczka serwera -> release-server/<wersja>/
python3 scripts/build_installer.py --out _site --release dist/<wersja>:local   # instalator lokalnie
python3 scripts/ci/changed_areas.py --base origin/master          # które joby CI uruchomiłaby zmiana
```

## 7. Ustawienia repozytorium (wykonuje właściciel)

1. **Ruleset dla `master`:**
   - zmiany tylko przez PR; przy jednym opiekunie *Required approvals* = 0 (autor nie może zatwierdzić
     własnego PR-u, więc wartość 1 zablokowałaby jego PR-y);
   - wymagany status `ci-ok` (opcjonalnie `CodeQL`); `ci.yml` uruchamia się na każdym PR, więc status zawsze się pojawi;
   - brak force-push;
   - liniowa historia według uznania.

   „Zatwierdzony merge”, czyli warunek publikacji obrazu, oznacza merge PR-u przy spełnionych regułach.
2. **Środowiska:** utwórz `ghcr`, `release` i `stable-release`, każde z *Required reviewers* (właściciel).
   `ghcr` i `release` mogą ograniczać wdrożenia do `master` i tagów `v*` oraz `server-v*` (wydania serwera
   używają środowiska `release`). `github-pages` tworzy się automatycznie.
3. **Pages:** Settings → Pages → Source: *GitHub Actions*. W środowisku `github-pages` dopuść też tagi `v*`
   (*Deployment branches and tags*), bo przy wydaniu strona jest wdrażana z przebiegu tagu.

**Kiedy co działa:** testy z `ci.yml` uruchamiają się od pierwszego pushu gałęzi. Ręczne workflowy
(`workflow_dispatch`), czyli *Release (firmware)* i *Release (server)* dla istniejącego tagu, *Promote release* i *Pages*, GitHub udostępnia
dopiero wtedy, gdy plik workflow jest na gałęzi domyślnej (`master`). Na `master` działa też publikacja obrazu
`edge`. Workflow wydania z pushu nowego tagu działa, jeśli otagowany commit zawiera jego plik (`release.yml`,
`release-server.yml`).
4. **Security:** włącz **Dependency graph** (bez niego job *Dependency review* na PR kończy się `Forbidden`
   i blokuje `ci-ok`), Private vulnerability reporting (używa go `SECURITY.md`), Dependabot alerts, Secret scanning + Push protection, Code scanning (CodeQL wysyła wyniki sam).
5. **Actions → General:** *Workflow permissions: Read repository contents* (domyślne tylko do odczytu). Opcjonalnie
   *Require actions to be pinned to a full-length commit SHA*.
6. **Pakiet GHCR:** po pierwszej publikacji sprawdź widoczność pakietu `gardencontrol-server` i jego powiązanie z repozytorium.
7. **Token agenta (fine-grained PAT, tylko to repozytorium):** *Contents* i *Workflows* — Read and write (push gałęzi
   z plikami workflow), *Pull requests* — Read and write (tworzenie PR-ów przez `gh pr create`; bez tego błąd
   „Resource not accessible by personal access token”), *Metadata* — Read. Bez *Administration*: ustawień
   repozytorium agent nie zmienia. Przy rulesecie z pkt 1 agent nie wypycha już bezpośrednio na `master`.
