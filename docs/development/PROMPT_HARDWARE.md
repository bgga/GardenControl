# Prompt na sesje z płytką

> **Stan 2026-12-27:** sesje stołowe 1–3 wykonane (kroki 1–5 poniżej, wyniki w `docs/HARDWARE_VALIDATION.md`
> rozdz. 5), bramka HIL zaliczona dla 0.4.0, 0.4.1, 0.5.0 i 0.6.0 (wydania stabilne). Na płytce działa sterownik 0.6.0, bez zaworów. Płytka jest podłączona do komputera właściciela z Windows 11,
> nie do serwera: polecenia wykonuje właściciel (PowerShell, `docs/FIRST_FLASH.md`), a wyniki wkleja do sesji.
> Aktualizacje wgrywa panel albo serwer, bez USB. Kolejna sesja zaczyna od „Następne kroki” w `docs/STATUS.md`. Przed każdym wgrywaniem: STOP i odcięcie
> zasilania zaworów (ADR-031).


Kontynuujemy GardenControl. Płytka Waveshare ESP32-S3-ETH-8DI-8RO bez PoE jest dostępna. Przeczytaj CLAUDE.md, docs/STATUS.md, HARDWARE.md, SAFETY.md, TESTING.md, DEPLOYMENT.md i rzeczywiste wyniki ostatniej sesji. Nie zaczynaj projektu od początku.

1. Sprawdź status kompilacji, artefakty i testy P0. Jeżeli coś nie przeszło, napraw to. Zweryfikuj manifest flash i sumy kontrolne.
2. Poprowadź mnie przez identyfikację rewizji sprzętu, właściwego portu USB, odczyt chip/flash/security info oraz backup fabrycznej Flash, jeśli możliwy. Zwróć uwagę, czy USB jest fizycznie dostępne z serwera, czy flash musi odbyć się na moim komputerze.
3. Przed operacją flash/erase poproś o zgodę i potwierdzenie poprawnego portu oraz odłączenia zaworów. Nie zmieniaj eFuse. Najpierw wgraj commissioning, nie uzbrajaj nawadniania.
4. Wykonaj krok po kroku testy HIL, zwłaszcza stan wszystkich przekaźników podczas resetu/boot/brownout oraz błąd I2C. Potwierdź DI, W5500, RTC, RS485 i SD w zakresie faktycznie dostępnego sprzętu. Jeśli nie możesz sam obserwować wyjść, poproś mnie o pomiar/obserwację. Zapisz wyniki, nie zgaduj.
5. Po zaliczeniu odpowiednich bramek przygotuj i za moją zgodą wgraj normalny firmware w trybie rozbrojonym. Skonfiguruj sieć i lokalne uwierzytelnienie. Nie używaj prawdziwych danych MQTT bez mojej zgody. Sprawdź panel WWW, MQTT, sekcje, harmonogramy, STOP i limity na odłączonych zaworach.
6. Wypisz czynności wymagane do bezpiecznej instalacji elektrycznej/hydraulicznej. Wdrożenie z wodą dopiero po osobnej zgodzie, weryfikacji i nadzorowanym teście pojedynczej sekcji. W razie niezaliczonej bramki pozostaw urządzenie rozbrojone.
7. Zaktualizuj docs/HARDWARE_VALIDATION.md, docs/STATUS.md i instrukcje. Ustal następny etap, nie deklaruj gotowości produkcyjnej przy brakujących pomiarach.
