# Sprzęt i źródła techniczne

## Model
Waveshare ESP32-S3-ETH-8DI-8RO, bez PoE, wariant RS485, zakupiony za 249 zł. Nie jest to wersja CAN ani wersja z wyjściami tranzystorowymi. Oczekiwany moduł ESP32-S3-WROOM-1U-N16R8: 16 MB Flash i 8 MB octal PSRAM; potwierdzić oznaczenia/odczyt po dostawie. 8 przekaźników COM/NO/NC, 8 DI, W5500 Ethernet, Wi-Fi, RTC, microSD/TF, RS485, USB-C, LED RGB i buzzer. Zasilanie zaciskowe 7–36 V DC; bez PoE. Nie zakładać jednoczesnego zasilania z USB i zacisków bez weryfikacji producenta.

## Wstępny profil pinów (dokumentacja, nie pomiar sprzętu)
| Funkcja | Wstępne mapowanie | Uwagi |
|---|---|---|
| Przekaźniki 1–8 | TCA9554/PCA9554-compatible I2C 0x20, bity 0–7 | konfiguracja ESPHome aktywna high; potwierdzić schemat, sekwencję inicjalizacji i polaryzację |
| I2C | SDA GPIO42, SCL GPIO41 | wspólny bus z RTC; mutex, timeout i obsługa błędów |
| DI1–DI8 | GPIO4–11 | przykładowe ESPHome odwraca stan i używa pull-up; sprawdzić układ izolacji i parametry wejść |
| W5500 | INT12, MOSI13, MISO14, SCLK15, CS16 | SPI, sprawdzić reset i zasilanie konkretnej rewizji |
| RS485 | TX17, RX18 | ustalić kierunek transmisji/auto-direction na podstawie schematu |
| RTC | PCF85063 (referencja ESPHome) | sprawdzić wariant, adres, flagę oscillator stop, baterię |
| microSD | GPIO45/47/48 | ustalić tryb SDMMC i pinout; wiki angielska opisuje niepełne linie SPI/TF, nie zgadywać CS |
| LED / buzzer | GPIO38 (WS2812) / GPIO46 (PWM) | GPIO46 jest pinem strapping; sprawdzić stan startowy. Od 0.3.0 wskaźnik stanu i sygnały dźwiękowe (ADR-030), kolejność kolorów i częstotliwość do potwierdzenia w HIL-24/25 |
| BOOT | GPIO0 | nie używać jako wyjścia; nie zamieniać z przyciskiem bezpieczeństwa |

Dane z konfiguracji ESPHome są punktem startowym, nie gwarancją dla każdego PCB. Pobierz schemat i przykładowy firmware, zapisz w docs/HARDWARE_VALIDATION.md wersję dokumentacji, odnośniki, rozbieżności, potwierdzenia. Jeżeli nie da się ustalić stanu bezpiecznego wyjść, firmware pozostaje rozbrojony.

## Instalacja nawadniania (założenia do potwierdzenia)
- Około 400 m² trawnika i 84 m rabat; sekcje zraszaczy i kroplujące mogą wymagać różnych parametrów. Dokładna liczba i mapa sekcji nieustalone.
- Standardowe zawory normalnie zamknięte 24 V AC (założenie; sprawdzić faktyczny model). Osobne zasilanie sterownika DC i transformator izolowany 24 V AC dla zaworów. Nie podawać AC na wejście zasilania DC. Dobór VA według prądu rozruchowego, pracy i liczby jednocześnie otwartych cewek, z zapasem.
- Przełączanie obwodu zaworu przez COM–NO, wspólny powrót do transformatora. Parametry styków dla obciążenia indukcyjnego, bezpieczniki, warystor/RC dobrane do AC i zaworów. Nie stosować zwykłej diody flyback na cewce AC. Oddzielić obwody, stosować właściwe zaciski, obudowę, ochronę wilgoci. 230 V po stronie instalacji powinien wykonać kompetentny elektryk.
- Zawór główny (jeżeli stosowany) zajmuje jedno wyjście; 8 przekaźników = maks. 8 sekcji bez master valve albo 7 z master valve. Pompa tylko przez odpowiedni stycznik/sterownik, nie bezpośrednio bez oceny obciążenia.
- Przepływomierz impulsowy: ustalić typ sygnału, poziomy, zasilanie, izolację i maksymalną częstotliwość wejścia DI. Nie zakładać, że dowolny czujnik będzie kompatybilny. Czujniki analogowe przez RS485 lub dedykowany interfejs.
- Rozszerzenie: Waveshare Modbus RTU Relay (B) 8 kanałów, niezakupione. Wspólna magistrala A/B (terminacja/bias zgodnie z dokumentacją), unikalne adresy, wspólne parametry transmisji, niezależne zasilanie. Nie używać zewnętrznych wyjść do wody bez potwierdzonego timeoutu sprzętowego lub niezależnego odcięcia.

## Źródła do analizy
- https://www.waveshare.com/wiki/ESP32-S3-ETH-8DI-8RO (schemat, demo, resources)
- https://www.waveshare.com/esp32-s3-eth-8di-8ro.htm
- https://devices.esphome.io/devices/waveshare-esp32-s3-eth-8di-8ro/ (mapowanie referencyjne)
- https://www.waveshare.com/wiki/Modbus_RTU_Relay_(B)
- https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/
- https://esphome.io/components/sprinkler/
- https://github.com/OpenSprinkler/OpenSprinkler-Firmware (inspiracja, respektować licencje)
- https://www.home-assistant.io/integrations/mqtt/#mqtt-discovery
- https://open-meteo.com/en/docs

Weryfikacja dokumentacyjna wstępna: 2026-12-10; schemat i fizyczna rewizja wymagają dalszego sprawdzenia.
