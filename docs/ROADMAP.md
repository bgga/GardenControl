# Roadmap i bramki jakości

## Przed dostawą płytki (najwyższy priorytet)
| Faza | Zadania | Warunek ukończenia |
|---|---|---|
| 0 | Audyt źródeł, profil sprzętowy, toolchain, repo, ADR | udokumentowane różnice i wersje; odtwarzalna konfiguracja build |
| 1 | Rdzeń, fake HAL, zegar, maszyna stanów, scheduler, limity | testy normalne i awaryjne hosta zielone |
| 2 | Adapter Waveshare, I2C/relay, DI, W5500, RTC, serial | kompilacja ESP32-S3; ryzyka sprzętowe jawne; rozbrojony tryb commissioning |
| 3 | WWW/API, autoryzacja, konfiguracja, MQTT/HA | testy API i MQTT na lokalnym brokerze; UI działa w symulatorze |
| 4 | Symulator, testy E2E, dokumentacja, release | build rzeczywisty, manifest, sumy SHA256, instrukcja flash, raport |
| 5 | Jeżeli P0 stabilne: P1 historia, deszcz, czujniki, Modbus fake, OTA | każda funkcja testowana; sprzętowo niezweryfikowane rzeczy wyłączone |

Nie zaczynaj P2 przed stabilizacją P0. Realizuj P1 małymi fragmentami; nie blokuj kompilacji i testów przez funkcje bez sprzętu. Jeżeli zabraknie czasu/limitu, zachowaj działający stan i raport do wznowienia.

## Architektura hybrydowa (od 2026-12-11, ADR-024)
| Faza | Zadania | Warunek ukończenia | Stan |
|---|---|---|---|
| H0 | Domknięcie audytu, wydanie 0.2.0 do HIL | regresja + build odtwarzalny, tag `v0.2.0` | ukończona |
| H1 | Architektura hybrydowa, protokół `proto` 1 | dokumenty + addytywne zmiany firmware z testami i buildem bez ostrzeżeń | ukończona (0.3.0-dev) |
| H2 | Backend serwera | pytest, test E2E z symulatorami | ukończona |
| H3 | Frontend (PWA, PL/EN, jasny/ciemny) | typecheck, build, sprawdzenie w przeglądarce | ukończona |
| H4 | Docker Compose, Traefik, broker | obrazy zbudowane i uruchomione (profil `sim`, `mqtt`); Traefik tylko walidacja | ukończona (bez testu z Traefikiem) |
| H5 | Testy awarii sieci, brokera, serwera, sterownika | test E2E PASS | ukończona (symulator) |
| H6 | HIL protokołu `proto` 1, diody stanu i brzęczyka na płytce (HIL-21…25) | po HIL-01…20 | ukończona 2026-12-13 (HIL-21, 23, 24, 25 PASS; HIL-22 zamknięty decyzją właściciela; stany i zdarzenia przez MQTT do serwera sprawdzone potem w HIL-31) |
| H10 | Lokalna sygnalizacja: dioda RGB i brzęczyk (P1, ADR-030) | testy hosta, symulator, panel, build ESP32-S3 bez ostrzeżeń | ukończona; na płytce zweryfikowana (HIL-15/24/25), od 0.4.0 opcjonalna pulsacja |
| H7 | Tokeny API w panelu sterownika | panel + test w przeglądarce | ukończona |
| H8 | CI/CD: GitHub Actions, wydania, obraz GHCR, instalator ESP Web Tools (ADR-028) | lint + pełna regresja lokalnie; pierwszy przebieg na GitHubie | ukończona: CI, obraz GHCR, *Release* (od `v0.3.0-rc.1`), *Pages*, *Promote* (od `v0.4.0`, 2026-12-13); od 0.5.0 osobne wydania serwera (ADR-038) |
| H9 | OTA (P1) → dystrybucja firmware z serwera; przepływomierz → pomiar wody | każda funkcja testowana; sprzętowo niezweryfikowane wyłączone | OTA z panelu i z serwera w 0.4.0 (ADR-032/034), sprawdzone na płytce (HIL-26); przepływomierz: H21 |
| H11 | Bramka HIL i pierwsze wydanie stabilne | raport HIL, Promote | ukończona: `v0.4.0` stabilne 2026-12-13; od 0.4.1 status sprzętu z raportu HIL (ADR-037) |
| H12 | Uzbrojenie i wznowienie po zaniku zasilania (ADR-040, decyzja właściciela) | testy hosta, symulator, panel, build bez ostrzeżeń; HIL-28 | zaimplementowane 2026-12-14 (domyślnie wyłączone); HIL-28 pass 2026-12-17 (ADR-050) |
| H13 | Szybki test sekcji w trybie serwisowym (ADR-041), Cycle & Soak z przeplataniem (ADR-042, P1), liczniki eksploatacyjne (ADR-043) — prośby właściciela 2026-12-14 | testy hosta, symulator, panel, build bez ostrzeżeń; HIL-29, HIL-30 | zaimplementowane 2026-12-14 (sesja 19); HIL-29/30 pass 2026-12-17; serwer: tylko faza `soak` (liczniki i test w serwerze — backlog) |
| H14 | Przycisk uzbrojenia i kolory diody dla trybów (ADR-045) — prośba właściciela 2026-12-16 | testy hosta, symulator, panel, build bez ostrzeżeń; HIL-32 | zaimplementowane 2026-12-16 (sesja 22); HIL-32 pass 2026-12-17 |
| H15 | Reguły dni podlewania i okres w roku (ADR-047), korekta miesięczna i sekcji (ADR-048) — decyzja właściciela 2026-12-17 | testy hosta, symulator, panel, serwer, build bez ostrzeżeń | zaimplementowane 2026-12-17 (sesja 24), w sterowniku, panelu, kalendarzu i edytorze serwera; na płytce sprawdzona korekta miesięczna, reguły dni i okres w roku — nie |
| H16 | Panel sterownika w stylu serwera (ADR-049) — decyzja właściciela 2026-12-17 | symulator, zrzuty jasny/ciemny i telefon, build bez ostrzeżeń | zaimplementowane 2026-12-17 (sesja 27) |
| H17 | Wydanie stabilne 0.5.0 firmware i serwera | HIL-28…33, kontrola obrazu wydania na płytce, raport HIL, Promote | ukończona 2026-12-19 (sesja 29): `v0.5.0` i `server-v0.5.0` |
| H18 | RS485: moduł wejść analogowych Waveshare 25821 i czujnik ciśnienia 0–16 bar, 4–20 mA — decyzja właściciela 2026-12-19 | ADR, testy hosta, symulator, panel, sprawdzenie RS485 na płytce; HIL-34, HIL-36 | etap 1 (magistrala, wykrywanie, zakładka; ADR-052) zaimplementowany 2026-12-19, na płytce moduł wykryty i odczytywany, HIL-34 zamknięty 2026-12-26 (ADR-062); etap 2: odczyt ciśnienia w barach (ADR-054, 0.6.0-rc.3) zaimplementowany 2026-12-19, HIL-36 zamknięty 2026-12-21; etap 3: historia z pracującą sekcją i wykresy w serwerze (ADR-055, serwer 0.6.0-rc.1) zaimplementowane 2026-12-19; etap 4: dowolny liniowy czujnik 4–20 mA, alarmy progowe, MQTT/Home Assistant, edycja z serwera (ADR-057, 0.6.0-rc.5, serwer 0.6.0-rc.2) zaimplementowany 2026-12-19, HIL-37 zamknięty 2026-12-26 bez prób z przewodami (ADR-062) |
| H19 | Wyświetlacz OLED (ADR-061) | testy hosta, symulator, panel, build ESP32-S3 bez ostrzeżeń, HIL-39 | zaimplementowane (0.6.0-rc.9), działa na płytce (0.6.0-rc.11); HIL-39 zamknięty decyzją właściciela 2026-12-23, bez próby zwarcia przewodów |
| H19 | Deszcz przerywa trwający program z harmonogramu (dziś blokuje tylko start) — uzgodnione 2026-12-17 | ADR, testy hosta, symulator, próba na płytce; HIL-35 | zaimplementowane 2026-12-19 (sesja 31, ADR-053, 0.6.0-rc.2), HIL-35 pass 2026-12-21 |
| H20 | Wydanie stabilne 0.6.0 firmware i serwera | HIL-34…39, kontrola obrazu wydania na płytce, raport HIL, Promote | ukończona 2026-12-27 (sesja 40): `v0.6.0` i `server-v0.6.0`; HIL-34 i HIL-37 zamknięte bez prób z przewodami (ADR-062) |
| H21 | Przepływomierz impulsowy YF-B10 (ADR-063) — prośba właściciela 2026-12-31 | etap 1: testy hosta, symulator, panel, build bez ostrzeżeń, HIL-40 na sucho; etap 2: ADR, próby z wodą | etap 1 (l/min, suma, kalibracja, MQTT/HA) zaimplementowany 2026-12-31 (0.7.0-rc.1), na płytce liczy impulsy przy dmuchaniu, HIL-40 w toku; etap 2 (alarmy, litry na sekcję, serwer, OLED) nie rozpoczęty |

Serwer nie przesuwa bramek bezpieczeństwa: wydanie bez własnego raportu HIL pozostaje UNVERIFIED_HARDWARE niezależnie od stanu serwera.

## Po dostawie

Stan 2026-12-27: kroki 1–3 wykonane w sesjach stołowych 1–3 (wyniki: `HARDWARE_VALIDATION.md` rozdz. 5; MQTT na
brokerze produkcyjnym za zgodą właściciela), bramka HIL zaliczona dla 0.4.0, 0.4.1, 0.5.0 i 0.6.0. Przed krokiem 4: niezależne
odcięcie zasilania zaworów (ADR-031); Modbus (HIL-13) poza zakresem wersji stabilnej (ADR-035), bateria RTC
opcjonalna (bez niej czas po zaniku zasilania czeka na SNTP).

1. Odczyt oznaczeń, rewizji, logów i Flash ID, kopia fabrycznego firmware jeżeli możliwa; bez elektrozaworów.
2. Flash obrazu commissioning po świadomym zatwierdzeniu i identyfikacji portu. Weryfikacja wszystkich peryferiów i stanów przy starcie/awarii, szczególnie I2C i reset ekspandera. Raport HIL z prawdziwymi wynikami.
3. Flash docelowego obrazu, wciąż rozbrojony; LAN, logowanie, konfiguracja, testy funkcjonalne i MQTT na testowym brokerze. Przejście checklisty.
4. Zewnętrzna instalacja elektryczna i hydrauliczna zweryfikowana; pojedyncza sekcja pod nadzorem, przepływ i czasy. Dopiero po zaliczeniu odpowiednich bramek uzbrojenie harmonogramów.
5. P1 fizyczne czujniki i Modbus; walidacja rozszerzeń osobno, następnie P2 pogoda i optymalizacja.

## Definition of done
Kod i dokumentacja w repo, wyniki testów z dokładnymi komendami, brak tajemnic, powtarzalny build, znane ograniczenia. Dla każdej funkcji rozróżnij: not implemented / implemented / host-tested / compiled / hardware-validated. Nie używaj procentów jako substytutu dowodów. Utwórz `docs/STATUS.md` z aktualnym stanem i pierwszym następnym zadaniem. Wydanie przed HIL nie jest produkcyjne.
