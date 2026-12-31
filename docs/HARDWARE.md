# Sprzęt i źródła techniczne

## Model
Waveshare ESP32-S3-ETH-8DI-8RO, bez PoE, wariant RS485, zakupiony za 249 zł. Nie jest to wersja CAN ani wersja z wyjściami tranzystorowymi. Oczekiwany moduł ESP32-S3-WROOM-1U-N16R8: 16 MB Flash i 8 MB octal PSRAM. Odczyt z płytki 2026-12-12: ESP32-S3 rev v0.2 z 8 MB PSRAM w obudowie, flash 16 MB, napięcie flash 3,3 V z eFuse, Secure Boot i szyfrowanie wyłączone; od firmware 0.4.0 PSRAM włączony (octal 80 MHz, ADR-033), a Wi-Fi wymaga anteny zewnętrznej na złączu U.FL (moduł 1U); napis na PCB „ESP32-S3-POE-ETH-8DI-8RO” bez nadrukowanej rewizji, moduł PoE niewlutowany (wspólna PCB obu wariantów); moduł ESP32-S3-WROOM-1U (odczyt 2026-12-13). 8 przekaźników COM/NO/NC, 8 DI, W5500 Ethernet, Wi-Fi, RTC, microSD/TF, RS485, USB-C, LED RGB i buzzer. Zasilanie zaciskowe 7–36 V DC; bez PoE (HIL-06: płytka pracuje od około 4,5 V, pobór 100 mA przy 12 V, 140 mA z jednym przekaźnikiem; zalecane 12 V lub 24 V DC). Nie zakładać jednoczesnego zasilania z USB i zacisków bez weryfikacji producenta.

## Profil pinów (dokumentacja producenta i ESPHome, potwierdzenia z płytki w kolumnie „Uwagi”)
| Funkcja | Wstępne mapowanie | Uwagi |
|---|---|---|
| Przekaźniki 1–8 | TCA9554/PCA9554-compatible I2C 0x20, bity 0–7 | potwierdzone na płytce: bit P0–P7 = K1–K8, aktywny stan wysoki (HIL-08); stan trzymany przez reset i tryb pobierania (HIL-04) |
| I2C | SDA GPIO42, SCL GPIO41 | wspólny bus z RTC; na płytce odpowiadają 0x20, 0x51 i nieopisane w dokumentacji 0x53 (do ustalenia) |
| DI1–DI8 | GPIO4–11 | potwierdzone: zestyk bezpotencjałowy DIn–DGND aktywuje wejście, logika odwrócona (HIL-09); producent: wejście pasywne i aktywne 5–36 V, NPN/PNP, transoptor dwukierunkowy |
| W5500 | INT12, MOSI13, MISO14, SCLK15, CS16, RST GPIO39 | potwierdzone: DHCP, odłączenie i ponowne podłączenie kabla (HIL-10); RSTn (nóżka 37) połączony z GPIO39 — pomiar ciągłości |
| RS485 | UART1: TX17, RX18, bez pinu kierunku | zgodnie z wiki i demo producenta (demo: 8N1, bez DE); na płytce działa z modułem 25821 (HIL-34); podłączenie niżej |
| RTC | PCF85063 (referencja ESPHome) | 0x51 potwierdzony; gniazdo baterii puste — bez baterii czas po zaniku zasilania odrzucany (flaga OS, HIL-11); typ według strony produktu (odczytane dosłownie 2026-12-19): „1220 size (12mm diameter*2mm thickness), supports only rechargeable 3V~3.3V Batt”, czyli ładowalne ogniwo 3 V. Na pustym gnieździe przy włączonym zasilaniu jest 3,45 V (pomiar właściciela, 2026-12-19), więc płytka ładuje ogniwo. **Nie wkładać wprost** CR1220/CR2032 (nieładowalne) ani LIR (ładowane do 4,2 V). ML1220/ML2032 też nie: karta Maxell podaje ładowanie 3,1 V ± 0,15 V. Pasuje VL1220 (Panasonic, 3,25–3,55 V, prąd do ok. 0,5 mA; prąd ładowania płytki niezmierzony). Propozycja, niesprawdzona na płytce: CR2032 w osobnym koszyku przez szeregowy rezystor 1 kΩ i diodę 1N4148 (katoda do plusa gniazda), która blokuje ładowanie. Schematu płytki producent nie publikuje. Podtrzymanie czasu: po kilkunastu–kilkudziesięciu sekundach bez zasilania czas był ważny (2026-12-19), dłuższa próba nie była robiona |
| microSD | GPIO45/47/48 | ustalić tryb SDMMC i pinout; z kartą start poprawny, strapping `0x1b` zamiast `0x1a` (GPIO45 ignorowany dzięki eFuse VDD_SPI, HIL-14); obsługa karty niezaimplementowana |
| LED / buzzer | GPIO38 (WS2812) / GPIO46 (PWM) | potwierdzone: dioda w kolejności RGB, brzęczyk pasywny, najlepiej 4000 Hz, przy starcie cisza (HIL-15/24/25) |
| BOOT | GPIO0 | nie używać jako wyjścia; nie zamieniać z przyciskiem bezpieczeństwa |

Dane z konfiguracji ESPHome są punktem startowym, nie gwarancją dla każdego PCB. Pobierz schemat i przykładowy firmware, zapisz w docs/HARDWARE_VALIDATION.md wersję dokumentacji, odnośniki, rozbieżności, potwierdzenia. Jeżeli nie da się ustalić stanu bezpiecznego wyjść, firmware pozostaje rozbrojony.

### Listwa pinów 2×14
Odczytana z nadruku na [zdjęciu producenta](https://www.waveshare.com/w/upload/4/45/ESP32-S3-ETH-8DI-8RO-details-inter.jpg), wersja PoE.
Nadruk na płytce właściciela jest taki sam (zdjęcie, 2026-12-22). Dokumentacja producenta nie podaje opisu listwy ani dopuszczalnego prądu.

```
5V    5V  G   G   3V3  G  SCL  SDA  3V3  G   21  45  47  48
Vbus  G   DP  DN  3V3  G  Tx   Rx   3V3  G   0   1   2   3
```

- Wolne: GPIO1, GPIO2 (przeznaczone na wyświetlacz, ADR-061) i GPIO21. GPIO3 jest pinem strapping.
- Nie używać: SCL/SDA (GPIO41/42, przekaźniki i RTC), 0 (BOOT), 45/47/48 (karta microSD), DP/DN (USB).

### Wyświetlacz OLED (od 0.6.0, ADR-061)
Instrukcja ze schematem, ekranami i obudową: [OLED.md](OLED.md).

Opis listwy zgodny z nadrukiem na płytce, wyświetlacz działa w tym podłączeniu; HIL-39 zamknięty 2026-12-23, bez próby zwarcia przewodów.
Moduł właściciela: 1,3 cala, „1.30"IIC Ver: 3.1”, taśma GME12864-77, piny od 1 do 4: GND, VCC, SCK, SDA. Układ nieoznaczony na płytce modułu;
działa z ustawieniem SH1106.

| Moduł OLED | Listwa płytki | Uwagi |
|---|---|---|
| VCC | 3V3 | **nie 5V**; zalecany bezpiecznik polimerowy w szereg |
| GND | G | |
| SDA | 1 (GPIO1) | |
| SCL (SCK) | 2 (GPIO2) | |

- Podłączać przy wyłączonym zasilaniu. Kolejność pinów na modułach bywa różna (VCC i GND zamienione): czytać opis przy złączu modułu.
- **Nie podłączać do pinów SCL i SDA listwy.** To magistrala przekaźników: jej błąd zatrzymuje podlewanie.
- Magistrala 100 kHz, przewód krótki. Moduły mają zwykle własne rezystory podciągające do VCC; sterownik włącza dodatkowo wewnętrzne.

## Instalacja nawadniania (założenia do potwierdzenia)
- Około 400 m² trawnika i 84 m rabat; sekcje zraszaczy i kroplujące mogą wymagać różnych parametrów. Dokładna liczba i mapa sekcji nieustalone.
- Standardowe zawory normalnie zamknięte 24 V AC (założenie; sprawdzić faktyczny model). Osobne zasilanie sterownika DC i transformator izolowany 24 V AC dla zaworów. Nie podawać AC na wejście zasilania DC. Dobór VA według prądu rozruchowego, pracy i liczby jednocześnie otwartych cewek, z zapasem.
- Przełączanie obwodu zaworu przez COM–NO, wspólny powrót do transformatora. Parametry styków dla obciążenia indukcyjnego, bezpieczniki, warystor/RC dobrane do AC i zaworów. Nie stosować zwykłej diody flyback na cewce AC. Oddzielić obwody, stosować właściwe zaciski, obudowę, ochronę wilgoci. 230 V po stronie instalacji powinien wykonać kompetentny elektryk.
- Zawór główny (jeżeli stosowany) zajmuje jedno wyjście; 8 przekaźników = maks. 8 sekcji bez master valve albo 7 z master valve. Pompa tylko przez odpowiedni stycznik/sterownik, nie bezpośrednio bez oceny obciążenia.
- Przepływomierz impulsowy: podłączenie i dane w rozdz. „Przepływomierz YF-B10”. Nie zakładać, że dowolny czujnik będzie kompatybilny. Czujniki analogowe przez RS485 lub dedykowany interfejs.
- Rozszerzenie: Waveshare Modbus RTU Relay (B) 8 kanałów, niezakupione. Wspólna magistrala A/B (terminacja/bias zgodnie z dokumentacją), unikalne adresy, wspólne parametry transmisji, niezależne zasilanie. Nie używać zewnętrznych wyjść do wody bez potwierdzonego timeoutu sprzętowego lub niezależnego odcięcia.

## Przepływomierz YF-B10 (od 0.7.0, ADR-063)
**Stan: UNVERIFIED_HARDWARE.** Na płytce sprawdzone (właściciel, 2026-12-31): przy zasilaniu 5 V czujnik daje impulsy, a dioda wejścia mruga
podczas dmuchania, a firmware 0.7.0-rc.1 liczy impulsy. HIL-40 jest w toku. Niesprawdzone: dokładność z wodą, wejścia przy częstotliwości
bliskiej 400 Hz, układ A z osobnym zasilaczem i układ B. Producent nie podaje schematu wejść ani ich największej częstotliwości.

| Dane czujnika | Wartość | Źródło |
|---|---|---|
| Zakres, dokładność | 2–50 l/min, ±5 %; ciśnienie do 1,75 MPa | etykieta i opis aukcji właściciela |
| Wzór | F = 8·Q − 4 (Hz, l/min), czyli 480 impulsów na litr; 50 l/min = 396 Hz | opis aukcji |
| Zasilanie | „znamionowe 24 V DC”; sygnał opisany przy 5 V: stan wysoki > 4,7 V, obciążenie ≤ 10 mA | opis aukcji |
| Przewody | czerwony plus, czarny minus, żółty impulsy | kolory z czujnika właściciela |
| Rodzaj wyjścia | zwiera wejście do minusa (próba 2026-12-31), przyjęto NPN; dla YF-B10 żadne źródło tego nie podaje, [YF-B6 tego samego typu](https://download.mikroe.com/documents/datasheets/YF-B6_Flow_Sensor_datasheet.pdf) ma „NPN” | wniosek |

Wejścia płytki: 5–36 V, optoizolowane dwukierunkowo, styk bezpotencjałowy albo NPN/PNP
([producent](https://www.waveshare.com/esp32-s3-eth-8di-8ro.htm)). Zwarcie DI z DGND aktywuje wejście (sprawdzone na płytce, HIL-09).

**Układ A, od niego zacząć: osobny zasilacz 5 V.** Czujnik zwiera DI do DGND, tak jak zwykły styk.

| Czujnik | Zasilacz 5 V | Płytka |
|---|---|---|
| czerwony | plus | — |
| czarny | minus | DGND |
| żółty | — | wolne wejście DI |

**DGND to nie minus zasilacza płytki.** Wejścia są odizolowane i mają własne zasilanie. Czarny przewód podłączony tylko do minusa zasilacza nie
zamyka obwodu i dioda nie reaguje. Pomiar właściciela: z żółtym w DI między minusem a DGND było 4,8 V, skaczące podczas dmuchania, a po odłączeniu
żółtego 0 V. Po połączeniu minusa z DGND dioda zaczęła mrugać.

**Tylko na stole: zasilanie z pinu 5 V płytki.** Czerwony do pinu 5 V, czarny do minusa zasilacza płytki **i** do DGND, żółty do DI. Tak wykonano
próbę 2026-12-31. To połączenie znosi izolację wejść, więc w instalacji użyć osobnego zasilacza 5 V z minusem tylko do DGND (układ A).

**Układ B, zasilanie 12–24 V.** Czerwony do plusa zasilacza i do zacisku COM, czarny do minusa, żółty do DI. COM jest wspólny dla wszystkich
wejść, więc wejścia zwierane do DGND mogą przestać działać. Nie używać, dopóki układ A nie działa i nie wiadomo, jak płytka zasila COM.

- Podłączać przy wyłączonym zasilaniu.
- **Nie łączyć układu A z zasilaniem wyższym niż 5 V.** Czujniki tego typu mają zwykle rezystor między sygnałem a plusem zasilania. Przy
  wyższym napięciu prąd mógłby płynąć przez wejście stale, a optoizolator jest dwukierunkowy: wejście byłoby ciągle aktywne.
- Kontrola: gdy turbinka powoli się obraca, dioda wejścia miga. Dioda świecąca stale lub wcale oznacza zły układ: odłączyć czujnik.
- Dmuchanie sprawdza tylko, czy impulsy dochodzą. Powietrze rozpędza turbinkę inaczej niż woda, więc l/min nic wtedy nie znaczą.
- Przy montażu w rurze: strzałka zgodna z przepływem, przed czujnikiem filtr. Kalibracja: panel, Konfiguracja → Wejścia.

## RS485 — podłączenie (od 0.6.0, ADR-052)
RS485 to dwa przewody (A i B), którymi sterownik rozmawia z wieloma modułami. Sterownik pyta (jest jedynym „masterem”),
moduł o podanym adresie odpowiada. Sterownik odczytuje moduły; zapisuje w nich tylko adres, gdy dodaje nowy moduł (ADR-056).

| Sterownik | Moduł | Uwagi |
|---|---|---|
| RS485 A+ | A (A+) | najlepiej skrętka; zamiana A z B nie powinna niczego uszkodzić, ale moduł nie odpowie |
| RS485 B− | B (B−) | druga żyła tej samej pary |
| — | zasilanie 7–36 V DC | z zasilacza sterownika lub osobnego; RS485 nie zasila modułu |

1. Łączyć przy wyłączonym zasilaniu obu urządzeń. Opisy zacisków sprawdzić na obudowach: producent podaje nazwy `A+`
   i `B-` w samouczku RS485, ale nie opisuje kolejności zacisków ani osobnego zacisku masy RS485.
2. Ustawienia muszą być wspólne dla całej magistrali. Moduł 25821 fabrycznie: 9600 b/s, 8N1 (strona produktu), takie są
   też domyślne ustawienia sterownika. Adres fabryczny to 1 (egzemplarz właściciela i opis
   projektu orimslav/modbus_8ch_ai_waveshare; producent go nie podaje).
3. Kilka modułów łączy się jeden za drugim, nie w gwiazdę; każdy z innym adresem (1–247). Nowe moduły mają ten sam adres,
   więc podłączać je **po jednym**: podłączyć, wyszukać, „Dodaj” (sterownik nada wolny adres), dopiero potem następny.
   Pierwszy moduł też musi opuścić adres 1 (przycisk „Nadaj wolny adres”).
4. Płytka ma rezystor 120 Ω włączany zworką. Włączać na obu końcach magistrali przy długim przewodzie albo gdy
   odczyty są niestabilne; przy kilku metrach zwykle nie jest potrzebny. Stan fabryczny zworki do sprawdzenia na płytce.
5. RS485 na płytce jest izolowany (wiki producenta), moduł 25821 też (strona produktu).

Moduł **Waveshare Modbus RTU Analog Input 8CH, SKU 25821:** 8 wejść 12-bit, wersja zwykła fabrycznie 0–20 mA (zworka
przy każdym wejściu założona), wersja (B) fabrycznie 0–10 V. Rejestry: wejścia FC04 `0x0000`–`0x0007`, zakresy FC03
`0x1000`–`0x1007` (0: 0–5 V / B 0–10 V, 1: 1–5 V / B 2–10 V, 2: 0–20 mA, 3: 4–20 mA, 4: kod 0–4096), adres `0x4000`,
wersja `0x8000`. Opis parzystości w rejestrze `0x2000` jest na wiki sprzeczny (even i odd zamienione), więc firmware
go nie używa.

Egzemplarz właściciela (zdjęcia obudowy i płytki, 2026-12-19): naklejka „V3”, na PCB „Rev 3.0”. Wersja zwykła, nie (B):
tabela na obudowie podaje 0–5 V, 1–5 V, 0–20 mA i 4–20 mA, a rezystory pomiarowe mają oznaczenie `2490` (249 Ω; (B) ma
499 Ω). Wszystkie 8 zworek wejść w pozycji `ON`, czyli pomiar prądu. Na złączu `120R` nie ma zworki, więc rezystor
końcowy jest odłączony. Zaciski: góra `7~36V`, `GND`, `AI1+`…`AI4-`; dół `A+`, `B-`, `AI5-`…`AI8+`; osobnego zacisku masy
RS485 nie ma. Wiki nie opisuje różnic między rewizjami sprzętu i podaje jeden protokół („V2”).

### Czujnik ciśnienia 4–20 mA, dwuprzewodowy (od 0.6.0-rc.3, ADR-054)
Czujnik właściciela: 0–16 bar, zasilanie 8–32 V według aukcji. Łączyć przy wyłączonym zasilaniu:

```
zasilacz (+) ──┬── 7~36V modułu
               └── czujnik (+)
czujnik (−) ────── AI1+
AI1− ──────┬────── GND modułu
zasilacz (−) ──┘
```

- Schemat na wiki modułu pokazuje prąd wpływający w `AIx+` i wypływający z `AIx-`; przy wejściu względem masy `AIN-` łączy
  się z masą, a osobne zasilacze muszą mieć wspólną masę.
- **Nigdy nie łączyć plusa zasilacza bezpośrednio z `AIx+`:** przez 249 Ω popłynie przy 24 V prawie 100 mA (producent
  zaleca najwyżej 5 V i 20 mA).
- Na wejściu modułu odkłada się do 5 V (249 Ω × 20 mA). Przy zasilaczu 24 V czujnik ma zapas, przy 12 V zostaje mu 8 V
  do ok. 16 mA, czyli do ok. 12 bar dla zakresu 0–16 bar.
- Zakres wejścia w module zostaje fabryczny, 0–20 mA: obejmuje 4–20 mA, a prąd poniżej 4 mA pokazuje przerwany przewód.
  Sterownik nie zapisuje niczego w module.
- Odczyt bez ciśnienia (właściciel, 2026-12-19): 3,98 mA, czyli 0,02 bar poniżej zera nominalnego.

### Inne przetworniki 4–20 mA (od 0.6.0-rc.5, ADR-057)
Podłączenie jak wyżej, o ile przetwornik jest dwuprzewodowy. Typ trzy- lub czteroprzewodowy ma osobne zasilanie, a do `AIx+` idzie
jego wyjście prądowe: decyduje karta katalogowa. Jedna wielkość zajmuje jedno wejście, więc sonda wilgotności i temperatury z dwoma
wyjściami potrzebuje dwóch wejść i dwóch czujników w konfiguracji. Wyjście musi być liniowe.

- **Tryby prądowe modułu.** Dokumentacja producenta: kod 2 (0–20 mA, fabryczny) daje 0–20000 µA, kod 3 (4–20 mA) daje
  4000–20000 µA. W trybie 3 przerwany przewód może więc wyglądać jak 4 mA. Zalecany jest tryb 0–20 mA; panel ostrzega przy drugim.
  Zachowanie prawdziwego modułu w trybie 3 poniżej 4 mA **nie jest sprawdzone**.
- **Górna granica.** W obu trybach moduł kończy się na 20000 µA. Przetwornik sygnalizujący awarię prądem 21 mA albo zwarcie
  przewodów wygląda tak samo jak koniec zakresu.
- **Rozdzielczość.** 12 bitów na 0–20 mA to ok. 5 µA, czyli ok. 0,03 % skali.
- **Prąd elektrozaworów.** `valve_current` wymaga przetwornika prądu przemiennego z izolowanym wyjściem 4–20 mA. Obwodu 24 V AC
  zaworów nie wolno podłączać do wejścia modułu. Pomiar obejmuje tylko to, co przechodzi przez przetwornik.

## Źródła do analizy
- https://www.waveshare.com/wiki/ESP32-S3-ETH-8DI-8RO (schemat, demo, resources)
- https://www.waveshare.com/esp32-s3-eth-8di-8ro.htm
- https://devices.esphome.io/devices/waveshare-esp32-s3-eth-8di-8ro/ (mapowanie referencyjne)
- https://www.waveshare.com/wiki/Modbus_RTU_Relay_(B)
- https://www.waveshare.com/wiki/Modbus_RTU_Analog_Input_8CH, https://www.waveshare.com/modbus-rtu-analog-input-8ch.htm (SKU 25821)
- https://www.waveshare.com/wiki/ESP32-S3-POE-ETH-8DI-8RO-RS485 (samouczek RS485 płytki)
- https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/
- https://esphome.io/components/sprinkler/
- https://github.com/OpenSprinkler/OpenSprinkler-Firmware (inspiracja, respektować licencje)
- https://www.home-assistant.io/integrations/mqtt/#mqtt-discovery
- https://open-meteo.com/en/docs

Weryfikacja dokumentacyjna wstępna: 2026-12-10. Weryfikacja na płytce: sesje stołowe 1–3, 2026-12-12/13, i próby 0.5.0, 2026-12-15…19 (`HARDWARE_VALIDATION.md`, rozdz. 5; raporty `docs/hil-reports/`). Rewizja PCB nie jest nadrukowana; schemat konkretnej rewizji nieustalony. Adres 0x53 na magistrali I2C nadal nieopisany.
