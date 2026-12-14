# Changelog — GardenControl Server

Format: [Keep a Changelog](https://keepachangelog.com/), wersjonowanie semantyczne. Serwer ma własną wersję
(`server/VERSION`) i wydania (tagi `server-vX.Y.Z`, `.github/workflows/release-server.yml`), niezależne od firmware
(ADR-038). Zmiany serwera do 0.4.3 włącznie są w [CHANGELOG.md](../CHANGELOG.md) (wydania łączone z firmware).

## [Unreleased] — 0.5.0

### Dodano
- **Faza „Wsiąkanie (Cycle & Soak)”** sterownika (`phase` = `soak`, firmware z ADR-042) w pulpicie i widoku
  sterownika; schemat `state` protokołu zna nową wartość. W tej fazie sterownik nic nie podlewa (stan jak bezczynny
  dla wykrywania nieaktualnego MQTT), a ponowienie konfiguracji czeka do `idle` jak dotąd.
- **Lista wydań firmware** w Ustawienia → Firmware zamiast wpisywania tagu (ADR-039): wydania firmware z repozytorium
  `GC_RELEASES_REPO` od 0.4.0 z obrazem sterownika, najnowsze na górze, z oznaczeniem stabilne/pre-release, datą
  i „pobrane”; przycisk odświeżania. Serwer pyta API GitHub najwyżej co 10 minut (odświeżenie: co 30 s), tylko dla
  administratora. Bez dostępu do GitHub tag można wpisać ręcznie jak dotąd. Nowy endpoint `GET /api/firmware/releases`.

### Poprawiono
- Błąd HTTP sterownika przy dodawaniu (np. `/info` zwraca 503) albo GitHub przy imporcie obrazu kończył się błędem
  500 zamiast komunikatu `device_info_failed` / `release_download_failed` (kolizja pola `status` z parametrem
  `ApiError`).

### Zmieniono
- **Własna wersja serwera:** `server/VERSION` (0.5.0-dev) zamiast wspólnego `VERSION` firmware. Obraz, `/api/health`
  i zakładka System pokazują wersję serwera. Wydanie serwera nie wymaga już nowego obrazu firmware ani raportu HIL.
- **Wydania serwera:** tag `server-vX.Y.Z` → testy serwera, obraz z testem dymnym i skanem,
  `ghcr.io/<owner>/gardencontrol-server:<wersja>` z atestacją, paczka `gardencontrol-server-<wersja>.tar.gz`
  i wydanie GitHub „GardenControl Server X” (nigdy *Latest*).
