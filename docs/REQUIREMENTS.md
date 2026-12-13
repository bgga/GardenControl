# Wymagania funkcjonalne GardenControl

## Cel i priorytety
Lokalny autonomiczny sterownik ogrodowy z własnym WWW i integracją HA. Podstawowe działanie bez Internetu, HA, MQTT i serwera. P0 = bezpieczne MVP; P1 = rozbudowa po stabilnym P0; P2 = przyszłe funkcje. Wszystkie funkcje sprzętowe wymagają walidacji przed faktycznym użyciem. Zapisuj status implementacji każdej grupy.

## P0 — niezbędne przed pierwszą próbą wdrożenia
- [ ] 8 lokalnych przekaźników, HAL pozwalający adresować do 32 wyjść; tylko dostępne i jawnie przypisane wyjścia aktywne. Symulator 8–32. Wejścia cyfrowe z konfiguracją NO/NC i debounce; brak niezweryfikowanej funkcji przepływu.
- [ ] Sekcje: stabilny ID, nazwa, opis/typ (zraszacz, kroplowanie, inne), przypisanie wyjścia, enabled, domyślny i maksymalny czas; unikalne mapowanie; ręczny start na czas, stop, odliczanie. Domyślnie jedna sekcja jednocześnie. Przerwa między sekcjami.
- [ ] Programy: nazwa, enabled, lista sekcji w ustalonej kolejności, indywidualne czasy, dni tygodnia, godziny startu, ręczny start, stop, kolejka z limitami, zapobieganie podwójnemu wykonaniu, najbliższy termin. Globalna korekta procentowa z zachowaniem limitów. Lokalny harmonogram, Europe/Warsaw, DST, SNTP i RTC.
- [ ] Tryby rozbrojony/automatyczny/ręczny/serwisowy/awaria; STOP ALL, blokada po awarii, ręczne potwierdzenie i osobne ponowne uzbrojenie. Opcjonalny master valve z bezpieczną sekwencją, jeśli został skonfigurowany; nie załączać automatyki przy pierwszym uruchomieniu.
- [ ] Ethernet DHCP, opcjonalny statyczny adres, hostname, status sieci; lokalny panel WWW, dane konfiguracyjne zapisane w pamięci nieulotnej; bezpieczny boot i recovery. Wi-Fi jako alternatywa w P1, chyba że jest potrzebne do konfiguracji.
- [ ] WWW: responsywny dashboard, sekcje, programy, ręczne podlewanie, tryby, sieć, MQTT, diagnostyka, historia ostatnich zdarzeń, alarmy; widoczny stan i STOP ALL, informacja o rozbrojeniu i pozostałym czasie. Użyteczna obsługa telefonu, lokalne zasoby, PL i przygotowanie i18n. Nie pokazywać fikcyjnych danych.
- [ ] API: uwierzytelnione operacje, walidacja, limity, stan i zdarzenia. MQTT Discovery, LWT, availability, stabilne identyfikatory; stan sekcji/programów, start/stop, czas, pozostały czas, alarm, tryb, next run, wersja, uptime. MQTT opcjonalny, żadnych retained komend start.
- [ ] Konfiguracja: wersjonowanie, walidacja, atomowy zapis lub dwie kopie, odzyskanie po błędzie, eksport/import bez sekretów domyślnie, reset z potwierdzeniem. Autoryzacja lokalna przed dostępem do komend (pierwsze uruchomienie przez bezpieczne lokalne provisioning). Nie wystawiać Internetowi.
- [ ] Wszystkie reguły z SAFETY.md, niezależne od panelu i HA; log przyczyny start/stop, błędów, pominiętych programów; ograniczona historia w RAM/Flash z kontrolą zużycia pamięci. Widoczny stan nieznany/niezweryfikowany.
- [ ] Powtarzalny build ESP32-S3 i tryb commissioning, host tests, symulator z tym samym rdzeniem, dokumentacja uruchomienia, raport testów i artefakty do flashowania. Żadnej automatycznej aktywacji sekcji przed testami fizycznymi.

## P1 — rozbudowa
- [ ] Harmonogramy: wielokrotne starty, co N dni, parzyste/nieparzyste, zakres dat, sezonowe programy, priorytety, pauza/wznowienie, pominięcie sekcji, tymczasowe zawieszenie, tryb urlopowy/zimowy/rain delay, Cycle & Soak; bezpieczne zachowanie po korekcie czasu, kolizjach i restarcie.
- [ ] Sekcje: ikony, grupowanie, kolejność, osobne korekty sezonowe, min/max, oczekiwany przepływ, zużycie wody. Równoległość jedynie opcjonalna po ocenie hydrauliki i limitów; przypisanie do źródeł wody w przyszłości.
- [ ] Master valve/pompa: opóźnienia otwarcia/zamknięcia, potwierdzona sekwencja, bezpieczne odcięcie. Pompa tylko przez właściwy układ wykonawczy.
- [ ] Przepływomierz: impulsy/litr, kalibracja, filtracja, l/min, objętość, przypisanie do sekcji/programu, czas stabilizacji; alarm braku/nadmiernego przepływu, przepływu przy zamkniętych zaworach, możliwego pęknięcia rury/uszkodzenia zraszacza. Bez czujnika nie raportować pomiaru ani nie udawać ochrony.
- [ ] Czujnik deszczu: NO/NC, delay po deszczu, wybrane sekcje. Ciśnienie w barach, progi i alarmy; poziom zbiornika, zalanie, otwarcie obudowy, temperatura, fizyczne START/STOP. Mapowanie funkcji DI; STOP programowy nie jest sprzętowym odcięciem.
- [ ] (poza zakresem wersji stabilnej, ADR-035) RS485 Modbus master, wiele urządzeń, adresy, baud/parity, timeouts, retry, dostępność, statystyki, ręczne dodawanie, odczyt stanu, rejestry i profile czujników. Pierwszy profil: Waveshare Modbus RTU Relay (B). Wspólny interfejs wyjść. Rozszerzenie 16/24/32; dopiero po niezależnej ochronie przed zablokowanym wyjściem. Skan tylko jawnie uruchomiony, odczytowy i na podłączonym busie, nie na sieci LAN.
- [ ] microSD: historia cykli, zdarzenia, alarmy, dzienny/tygodniowy/miesięczny/roczny agregat, retencja, rotacja, wykresy, podział sekcji, CSV/JSON; brak SD nie blokuje podstawowej pracy. Zapis poza pętlą bezpieczeństwa.
- [~] (0.4.0-dev, ADR-033: Wi-Fi STA WPA2/WPA3 jako drugie łącze, tryb `both` z pierwszeństwem Ethernetu, ponowne łączenie; bez provisioningu przez AP i bez automatycznego failoveru; niezweryfikowane na płytce — HIL-27) Sieć: Wi-Fi provisioning i fallback, mDNS, statyczny adres, SNTP/RTC, ponowne połączenie, opcjonalny failover po testach, bezpieczny AP z ograniczonym czasem dostępu. Diagnostyka pamięci, reset cause, storage, sieci, MQTT, RS485, syslog opcjonalny, raport bez sekretów.
- [~] (0.4.0-dev, ADR-032/034: lokalne WWW i GardenControl Server — token z uprawnieniem `firmware`, obrazy z wydań GitHub zgodne z SHA256SUMS; dwie partycje, integralność bez podpisu, rollback z kontrolą zdrowia, zakaz przy uzbrojeniu; niezweryfikowane na płytce — HIL-26) OTA przez lokalne WWW, dwie partycje aplikacji, weryfikacja integralności/autentyczności, rollback, kopia konfiguracji, wersja, changelog, recovery. Zakaz aktualizacji podczas podlewania; walidacja po boot przed oznaczeniem nowej aplikacji jako poprawnej.
- [ ] WWW rozbudowane: kalendarz, historia, wykresy, czujniki, konfiguracja Modbus/IO, logi, aktualizacje, tryb jasny/ciemny, PL/EN; przykładowy dashboard HA.
- [ ] MQTT: diagnostyka sieci, status Modbus, total water, flow, pressure, rain delay, sezonowa korekta, TLS (z walidacją certyfikatu), pełne jednostki i klasy HA, ponowne discovery po reconnect/HA birth.
- [ ] Zarządzanie: kopie na SD, migracja schematu, backup/restore, factory reset, oddzielny reset sieci, role read-only/admin, tokeny API, kontrola CSRF/XSS/brute force, bezpieczne hasła i tajemnice, HTTPS opcjonalny po weryfikacji zasobów. Bezpieczeństwo podstawowego uwierzytelnienia jest już P0.

- [x] Lokalna sygnalizacja (dodane 2026-12-11, ADR-030): dioda RGB pokazuje stan (gotowy, automat, podlewanie, ostrzeżenie, awaria, STOP), brzęczyk potwierdza STOP i alarmuje o awarii do potwierdzenia; jasność, cisza nocna, wyłączniki, test z panelu i REST. Tylko informacyjna, nigdy w ścieżce bezpieczeństwa. Status: zaimplementowane i przetestowane na hoście/symulatorze, sprzętowo niezweryfikowane (HIL-24/25).

## P2 — smart irrigation i wydanie
- [ ] Wilgotność gleby wielu czujników, przypisania sekcji, progi i histereza, integracja z HA/MQTT/Modbus. Ustalenie świeżości, wiarygodności i zasad przy awarii.
- [ ] Pogoda przez HA, opcjonalnie Open-Meteo: opady/prognoza, temperatura, wilgotność, wiatr, ET0, korekty, blokada mrozu i wiatru, odroczenie, jawne powody pominięcia i ręczne nadpisanie jedynie blokad niekrytycznych. Bez Internetu nie tracić podstawowej funkcji; strategia braku danych jawna.
- [ ] Dzienny/tygodniowy budżet wody, limity, koszty PLN/m³, optymalizacja, profile sezonowe, różne źródła wody, równoległość po walidacji.
- [ ] Opcjonalne dalsze profile płytek, profile Modbus, aktualizacje z GitHub (częściowo od 0.4.0-dev: serwer pobiera obraz z wydania na żądanie, ADR-034), CI, kompletna dokumentacja użytkownika i licencja open source do decyzji właściciela. Nie publikować samodzielnie.

## Serwer centralny (zmiana właściciela 2026-12-11)
Wymagania GardenControl Server (wiele sterowników, rejestracja, dostępność, sekcje, programy, ręczne sterowanie, historia, statystyki, koszty, pogoda, kalendarz, mapa, alarmy, powiadomienia, użytkownicy, kopie, firmware, PL/EN, jasny/ciemny, PWA) i ich stan: `docs/SERVER.md` rozdz. 8, `docs/STATUS.md`. Zasada nadrzędna: serwer opcjonalny, sterownik autonomiczny (ADR-024).

## Poza zakresem pierwszego wydania
Brak chmury, aplikacji mobilnej wymagającej serwera do podstawowej pracy, sterowania bez ograniczeń czasowych, samodzielnych zmian infrastruktury, produkcyjnej pracy przed HIL. Nie zakładać posiadania czujników, modułów rozszerzeń lub elektrozaworów o określonych parametrach.
