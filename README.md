# GardenControl — pakiet startowy dla Claude Code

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
