# Praca z Claude Code nad GardenControl

Projekt jest rozwijany z pomocą agenta Claude Code. Agent pracuje w granicach opisanych w [`CLAUDE.md`](../../CLAUDE.md):
- bez sudo i bez zmian w usługach hosta;
- bez flashowania bez płytki;
- testy MQTT tylko na izolowanym brokerze;
- bez publikowania bez zgody właściciela;
- dokumentacja po polsku, kod i commity po angielsku.

Każda faza kończy się aktualizacją [`docs/STATUS.md`](../STATUS.md), która jest dziennikiem prac i punktem wznowienia.

## Pliki dla agenta

| Plik | Rola |
|---|---|
| [`CLAUDE.md`](../../CLAUDE.md) | Trwałe instrukcje projektu i granice autonomii (czytane automatycznie przez Claude Code). |
| [`PROMPT_START.md`](PROMPT_START.md) | Pierwsza sesja: implementacja i testy bez płytki. |
| [`PROMPT_HARDWARE.md`](PROMPT_HARDWARE.md) | Sesje z płytką: testy HIL według [`HARDWARE_VALIDATION.md`](../HARDWARE_VALIDATION.md); pierwsza wykonana 2026-12-12/13. |

## Skille projektu (`.claude/skills/`)

Claude Code ładuje je sam, gdy pasują do zadania. Można je też wywołać ręcznie (`/gc-verify` itd.). Opisują powtarzalne czynności, żeby kolejne sesje nie odkrywały repozytorium od nowa i zużywały mniej tokenów. Gotowe skrypty leżą obok `SKILL.md`.

| Skill | Do czego |
|---|---|
| `gc-map` | mapa repozytorium: co gdzie leży, które pliki zmieniają się razem, pułapki |
| `gc-verify` | dobór testów do zmienionych plików (to samo mapowanie co w CI) i wyniki skrócone do podsumowań |
| `gc-ship` | gałąź, commit ze skanem adresu LAN i tokenów, PR, oczekiwanie na `ci-ok`, scalenie, CI na `master` i atestacja obrazu |
| `gc-firmware-feature` | lista kroków dla nowej funkcji firmware: rdzeń, konfiguracja, REST, sterownik, symulator, panel, testy, HIL, dokumentacja |
| `gc-ui-check` | sprawdzanie UI i zrzuty do README w odizolowanym środowisku demo (dwa symulatory, osobny serwer) |
| `gc-lan-redeploy` | przebudowa lokalnego kontenera serwera z kopią do wycofania i kontrolą zdrowia (adres z `.env`) |

Skrypty skilli sprawdzają `scripts/lint.sh` (ruff, shellcheck) i CI.

## Uruchomienie sesji

Zalecane: osobne konto lub odizolowana maszyna wirtualna bez dostępu do produkcyjnych usług i sekretów, sesja w `tmux`:

```bash
tmux new -s gardencontrol
claude --permission-mode acceptEdits "$(cat docs/development/PROMPT_HARDWARE.md)"
```

Odłączenie: Ctrl+B, potem D. Powrót: `tmux attach -t gardencontrol`.

Tryb `acceptEdits` nie zatwierdza wszystkich poleceń powłoki — sesja może zatrzymać się na pytaniu o uprawnienia.
Nie włączaj globalnego pomijania uprawnień na serwerze z innymi usługami. Pracę bez nadzoru prowadź tylko
w odizolowanej VM, z wąską listą dozwolonych poleceń. Limity modelu i sesji mogą przerwać pracę.

Wznowienie po przerwie:

> Przeczytaj CLAUDE.md i docs/STATUS.md, sprawdź stan Git i kontynuuj od następnego niewykonanego kroku. Nie zaczynaj od nowa.

## Historia

Repozytorium zaczęło się jako pakiet startowy: specyfikacja (`docs/REQUIREMENTS.md`, `HARDWARE.md`, `ARCHITECTURE.md`,
`SAFETY.md`, `ROADMAP.md`, `TESTING.md`, `DEPLOYMENT.md`) i prompty, bez kodu. Firmware, testy, symulator, serwer i
pipeline powstały w kolejnych sesjach. Przebieg prac: [`STATUS.md`](../STATUS.md); decyzje:
[`DECISIONS.md`](../DECISIONS.md); audyt wersji 0.1.0: [`AUDIT_REPORT.md`](../AUDIT_REPORT.md).

Dokumentacja Claude Code: https://code.claude.com/docs/en/cli-reference, https://code.claude.com/docs/en/permission-modes.
