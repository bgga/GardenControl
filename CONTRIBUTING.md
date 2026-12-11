# Współpraca i rozwój

## Środowisko

Wszystko instaluje się w katalogu projektu z przypiętych plików blokad — bez `sudo` i bez zmian globalnych:

```bash
scripts/setup-dev.sh          # .venv (cmake, ninja), .venv-mqtt (broker testowy), .venv-server, UI (npm ci), narzędzia
scripts/setup-toolchain.sh    # ESP-IDF v5.5.6 w .toolchain/ (tylko do budowy firmware)
```

Wymagania: Linux x86_64, Python 3.13, GCC 14 lub nowszy, Node 24, git. Docker jest opcjonalny.

## Przed wysłaniem zmian

```bash
scripts/test.sh               # pełna regresja: testy jednostkowe (+ASan/UBSan, TSan), symulacje awarii, MQTT E2E, serwer, UI
scripts/lint.sh               # ruff, shellcheck, clang-tidy, actionlint, zizmor, compose
scripts/build.sh              # przy zmianach firmware: oba obrazy ESP32-S3 bez ostrzeżeń
```

CI ([CI_CD.md](docs/CI_CD.md)) wykonuje te same skrypty. Pull request musi przejść status `ci-ok`.

## Zasady

- **Bezpieczeństwo przed funkcjami.** Każda zmiana zachowania wyjść musi zachować inwarianty z
  [SAFETY.md](docs/SAFETY.md) i mieć test, który by je złamał.
- **Firmware działa sam.** Podlewanie nie może zależeć od serwera, MQTT ani Internetu. Serwer nie omija
  zabezpieczeń sterownika.
- **Bez sprzętu nie ma walidacji sprzętowej.** Wynik z symulatora oznaczaj jako symulator. Funkcje
  niezaimplementowane oznaczaj jako niedostępne. Nie twórz atrap udających działanie.
- **Języki.**
  - Po polsku: dokumentacja i interfejs (zawsze także po angielsku — PL i EN).
  - Po angielsku: kod, identyfikatory, komentarze i komunikaty commitów.
- **Zależności.** Przypinaj wersje dokładnie (pliki blokad, `npm` z `--ignore-scripts`). Nowe narzędzia CI
  dodawaj z hashem lub SHA-256. Akcje GitHub przypinaj do pełnego SHA commita.
- **Bez sekretów w repozytorium.** Konfiguracja lokalna (`.env`, hasła, tokeny) pozostaje poza Gitem.
- **Decyzje.** Większe decyzje zapisuj jako ADR w [DECISIONS.md](docs/DECISIONS.md), a stan prac w
  [STATUS.md](docs/STATUS.md).

## Licencja wkładu

Wysyłając zmiany, zgadzasz się na ich udostępnienie na licencji projektu: [Apache-2.0](LICENSE), sekcja 5 licencji.
