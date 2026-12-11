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
| [`PROMPT_HARDWARE.md`](PROMPT_HARDWARE.md) | Sesja po dostawie płytki: testy HIL według [`HARDWARE_VALIDATION.md`](../HARDWARE_VALIDATION.md). |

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
