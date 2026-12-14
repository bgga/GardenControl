# Changelog — GardenControl Server

Format: [Keep a Changelog](https://keepachangelog.com/), wersjonowanie semantyczne. Serwer ma własną wersję
(`server/VERSION`) i wydania (tagi `server-vX.Y.Z`, `.github/workflows/release-server.yml`), niezależne od firmware
(ADR-038). Zmiany serwera do 0.4.3 włącznie są w [CHANGELOG.md](../CHANGELOG.md) (wydania łączone z firmware).

## [Unreleased] — 0.5.0

### Zmieniono
- **Własna wersja serwera:** `server/VERSION` (0.5.0-dev) zamiast wspólnego `VERSION` firmware. Obraz, `/api/health`
  i zakładka System pokazują wersję serwera. Wydanie serwera nie wymaga już nowego obrazu firmware ani raportu HIL.
- **Wydania serwera:** tag `server-vX.Y.Z` → testy serwera, obraz z testem dymnym i skanem,
  `ghcr.io/<owner>/gardencontrol-server:<wersja>` z atestacją, paczka `gardencontrol-server-<wersja>.tar.gz`
  i wydanie GitHub „GardenControl Server X” (nigdy *Latest*).
