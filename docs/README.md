# Dokumentacja GardenControl

Dokumentacja jest po polsku. Zacznij od [README projektu](../README.md); poniżej wszystkie dokumenty pogrupowane
według tego, czego szukasz.

## Użytkowanie i instalacja
| Dokument | Zawartość |
|---|---|
| [WIRING.md](WIRING.md) | Podłączenie krok po kroku z rysunkami: zaciski, zasilanie, elektrozawory, przyciski, RS485, czujniki 4–20 mA, pierwsze uruchomienie |
| [HOW_IT_WORKS.md](HOW_IT_WORKS.md) | Jak działa system, w obrazkach: tryby, plan, Cycle & Soak, korekty, zabezpieczenia, dioda, aktualizacja, serwer |
| [SERVER.md](SERVER.md) | GardenControl Server: Docker, broker MQTT, Traefik, dodawanie sterowników, role, kopie, aktualizacje |
| [DEPLOYMENT.md](DEPLOYMENT.md) | Build firmware, symulator, pierwsze uruchomienie płytki, odzyskiwanie |
| [FIRST_FLASH.md](FIRST_FLASH.md) | Pierwsze wgranie firmware na płytkę krok po kroku (esptool, kopia fabryczna, commissioning) |
| [MQTT.md](MQTT.md) | Tematy MQTT i integracja z Home Assistant (discovery) |
| [API.md](API.md) | REST API v1 sterownika: uwierzytelnianie, tokeny, zasoby, kody błędów |

## Sprzęt i bezpieczeństwo
| Dokument | Zawartość |
|---|---|
| [SAFETY.md](SAFETY.md) | Inwarianty bezpieczeństwa — nadrzędne wobec wszystkich funkcji |
| [HARDWARE.md](HARDWARE.md) | Płytka Waveshare ESP32-S3-ETH-8DI-8RO: profil, źródła, ograniczenia elektryczne |
| [OLED.md](OLED.md) | Wyświetlacz OLED: podłączenie, ustawienia, wszystkie ekrany na obrazkach, obudowa do druku 3D |
| [FLOW_METER.md](FLOW_METER.md) | Przepływomierz YF-B10: podłączenie z rysunkami, schemat, zasilanie 5 V, montaż w rurze, kalibracja |
| [HARDWARE_VALIDATION.md](HARDWARE_VALIDATION.md) | Profil pinów, checklista testów HIL i wyniki z płytki |
| [hil-reports/](hil-reports/README.md) | Raporty HIL — warunek oznaczenia wydania jako stabilnego; [0.4.0](hil-reports/0.4.0.json) — pierwsze wydanie stabilne, [0.6.0](hil-reports/0.6.0.json) — obecne |

## Architektura i protokoły
| Dokument | Zawartość |
|---|---|
| [HYBRID_ARCHITECTURE.md](HYBRID_ARCHITECTURE.md) | Całość systemu: autonomiczny sterownik + opcjonalny serwer, podział odpowiedzialności, awarie |
| [ARCHITECTURE.md](ARCHITECTURE.md) | Firmware: moduły, model danych, maszyna stanów, układ repozytorium |
| [PROTOCOL.md](PROTOCOL.md) | Protokół serwer ↔ sterownik (`proto` 1): MQTT, REST, potwierdzenia, ochrona przed powtórzeniem |
| [REQUIREMENTS.md](REQUIREMENTS.md) | Wymagania funkcjonalne P0/P1/P2 |
| [DECISIONS.md](DECISIONS.md) | Decyzje architektoniczne (ADR-001…) |
| [`shared/protocol/`](../shared/protocol/README.md) | Schematy JSON wiadomości protokołu |

## Rozwój, testy i wydania
| Dokument | Zawartość |
|---|---|
| [CONTRIBUTING.md](../CONTRIBUTING.md) | Środowisko deweloperskie, testy, zasady zmian |
| [TESTING.md](TESTING.md) | Testy hosta, integracyjne, sprzętowe; kryteria odbioru |
| [CI_CD.md](CI_CD.md) | GitHub Actions: CI, skany bezpieczeństwa, wydania, obraz w GHCR, instalator ESP Web Tools |
| [ROADMAP.md](ROADMAP.md) | Etapy i bramki jakości |
| [development/AI_WORKFLOW.md](development/AI_WORKFLOW.md) | Praca z Claude Code: zasady, prompty sesji |

## Stan projektu i historia
| Dokument | Zawartość |
|---|---|
| [STATUS.md](STATUS.md) | Dziennik prac: co zrobione, wyniki testów, ryzyka, pytania, następne kroki |
| [../CHANGELOG.md](../CHANGELOG.md) | Zmiany w kolejnych wersjach firmware (do 0.4.3 także serwera) |
| [../server/CHANGELOG.md](../server/CHANGELOG.md) | Zmiany w kolejnych wersjach serwera (od 0.5.0, ADR-038) |
| [releases/0.2.0.md](releases/0.2.0.md) | Informacje o wydaniu 0.2.0 (wersja do testów stołowych) |
| [AUDIT_REPORT.md](AUDIT_REPORT.md) | Audyt wersji 0.1.0: 96 ustaleń, poprawki, otwarte ryzyka |
| [AUDIT_0.3.0-dev.md](AUDIT_0.3.0-dev.md) | Audyt 0.3.0-dev (firmware `proto` 1, serwer, CI/CD) i alerty CodeQL: 27 ustaleń, poprawki, backlog |

## Zrzuty ekranu
Pliki w [`images/`](images/) — wszystkie z symulatora (bez sprzętu). Opisy: [README projektu](../README.md#zrzuty-ekranu).
Ekrany wyświetlacza w [`images/oled/`](images/oled/) tworzy `scripts/gen_oled_images.py`; są tam też schemat, render i zdjęcie obudowy. Opisy: [OLED.md](OLED.md).
Rysunki podłączenia w [`images/wiring/`](images/wiring/) i [`images/flow/`](images/flow/) tworzy `scripts/gen_wiring_images.py`. Opisy: [WIRING.md](WIRING.md), [FLOW_METER.md](FLOW_METER.md).
Rysunki działania w [`images/how/`](images/how/) tworzy `scripts/gen_concept_images.py`. Opisy: [HOW_IT_WORKS.md](HOW_IT_WORKS.md).
