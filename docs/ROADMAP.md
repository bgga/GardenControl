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

## Po dostawie
1. Odczyt oznaczeń, rewizji, logów i Flash ID, kopia fabrycznego firmware jeżeli możliwa; bez elektrozaworów.
2. Flash obrazu commissioning po świadomym zatwierdzeniu i identyfikacji portu. Weryfikacja wszystkich peryferiów i stanów przy starcie/awarii, szczególnie I2C i reset ekspandera. Raport HIL z prawdziwymi wynikami.
3. Flash docelowego obrazu, wciąż rozbrojony; LAN, logowanie, konfiguracja, testy funkcjonalne i MQTT na testowym brokerze. Przejście checklisty.
4. Zewnętrzna instalacja elektryczna i hydrauliczna zweryfikowana; pojedyncza sekcja pod nadzorem, przepływ i czasy. Dopiero po zaliczeniu odpowiednich bramek uzbrojenie harmonogramów.
5. P1 fizyczne czujniki i Modbus; walidacja rozszerzeń osobno, następnie P2 pogoda i optymalizacja.

## Definition of done
Kod i dokumentacja w repo, wyniki testów z dokładnymi komendami, brak tajemnic, powtarzalny build, znane ograniczenia. Dla każdej funkcji rozróżnij: not implemented / implemented / host-tested / compiled / hardware-validated. Nie używaj procentów jako substytutu dowodów. Utwórz `docs/STATUS.md` z aktualnym stanem i pierwszym następnym zadaniem. Wydanie przed HIL nie jest produkcyjne.
