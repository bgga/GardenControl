# Build firmware, symulator i pierwsze uruchomienie płytki

## Build firmware

Na Linux x86_64, jako zwykły użytkownik bez `sudo`. Toolchain instaluje się w katalogu projektu:

```bash
scripts/setup-toolchain.sh    # ESP-IDF v5.5.6 (przypięty commit, weryfikowany) w .toolchain/, cel esp32s3
scripts/build.sh              # obrazy controller + commissioning, pakiet dist/<wersja>/
```

`dist/<wersja>/` zawiera:
- **oba obrazy:** bootloader, tablicę partycji, `ota_data_initial`, aplikację `.bin` i `.elf`, `flasher_args.json`
  i `sdkconfig`;
- **`manifest.json`:** adresy flash wzięte z builda, SHA-256, wersję toolchainu i commit Git;
- **`SHA256SUMS`**;
- **`FLASHING.md`:** polecenia esptool;
- **`THIRD_PARTY_NOTICES.md`:** licencje komponentów.

Skrypt niczego nie flashuje. Build jest odtwarzalny (`CONFIG_APP_REPRODUCIBLE_BUILD`): ten sam commit daje te same
obrazy.

Gotowe obrazy są też w wydaniach GitHub (najpierw *pre-release*, stabilne po raporcie HIL; pierwsze stabilne: 0.4.0, obecnie 0.6.0)
oraz w [instalatorze przeglądarkowym](https://bgga.github.io/GardenControl/) — [CI_CD.md](CI_CD.md).

## Symulator

```bash
scripts/run-simulator.sh                     # http://127.0.0.1:18080/ — kod konfiguracyjny w konsoli, dane w ./sim-data
scripts/run-simulator.sh --outputs 16 --modbus   # + symulowany moduł przekaźników Modbus
```

- **Rdzeń:** ten sam co w firmware, ze sprzętem zastąpionym atrapami. Panel ma wyraźny pasek „SYMULATOR”.
- **Sieć:** domyślnie słucha tylko na `127.0.0.1`. Dostęp z innego komputera przez tunel SSH:
  `ssh -L 18080:127.0.0.1:18080 <użytkownik>@<host>`, a potem http://127.0.0.1:18080/.
- **MQTT:** testuj wyłącznie z lokalnym brokerem testowym (`scripts/mqtt-test-broker.sh`, `127.0.0.1:18883`),
  nigdy z produkcyjnym Home Assistant.

## Pierwsze uruchomienie płytki
![Osiem kroków: sama płytka, kopia fabryczna, obraz testowy, obraz sterownika, zasilacz, ustawienia, próba na sucho, jedna sekcja z wodą](images/how/first-start.svg)

Instrukcja krok po kroku z komendami (esptool, kopia fabryczna, NVS, commissioning, konsola): [FIRST_FLASH.md](FIRST_FLASH.md).
Pełna checklista z kryteriami: [HARDWARE_VALIDATION.md](HARDWARE_VALIDATION.md). W skrócie:

1. **Bez obciążeń.**
   - Odłącz wszystkie elektrozawory i urządzenia wykonawcze. Po instalacji: przed każdym wgrywaniem firmware lub
     podłączeniem USB do komputera — STOP i odcięcie zasilania zaworów (w trybie pobierania przekaźnik zostaje
     włączony, HIL-04, ADR-031).
   - Sprawdź model i rewizję płytki oraz zasilanie. Nie zasilaj płytki jednocześnie z kilku źródeł.
2. **Port.**
   - Zidentyfikuj port szeregowy: Linux `ls -l /dev/serial/by-id/`, Windows — Menedżer urządzeń.
   - Flashuj z komputera, do którego płytka jest podłączona przez USB.
3. **Kopia i odczyt.**
   - Odczytaj informacje o układzie, flash i zabezpieczeniach (`esptool`, składnia według wersji).
   - Kopię fabrycznego flash rób tylko wtedy, gdy zabezpieczenia na to pozwalają. Przechowuj ją prywatnie,
     bo może zawierać dane uwierzytelniające.
   - Nie kasuj flash ani nie zmieniaj eFuse na ślepo.
4. **Commissioning.**
   - Wgraj obraz `commissioning` ([FIRST_FLASH.md](FIRST_FLASH.md) albo instalator przeglądarkowy). Jest zawsze
     rozbrojony.
   - Sprawdź przekaźniki, wejścia, I2C, RTC i Ethernet według checklisty HIL. Wszystko bez wody.
5. **Obraz sterownika.**
   - Wgraj obraz `controller` dopiero po zaliczeniu bramki. Sterownik startuje rozbrojony.
   - Ustaw hasło (kod konfiguracyjny z konsoli USB), strefę czasową, sekcje i limity.
   - MQTT najpierw z brokerem testowym. Produkcyjny broker podłączaj tylko z osobnym kontem i ACL.
6. **Zawory.**
   - Podłączaj je dopiero po sprawdzeniu instalacji elektrycznej i hydraulicznej, najlepiej z niezależnym
     zaworem głównym.
   - Zacznij od pojedynczej sekcji pod nadzorem. Harmonogramy automatyczne włączaj na końcu.

## Odzyskiwanie

Jeśli firmware nie startuje:
1. Odłącz obciążenia.
2. Zachowaj log z konsoli USB.
3. Wgraj obraz `commissioning` albo kopię fabryczną, zgodnie ze stanem zabezpieczeń układu.

Nie wymuszaj kasowania ani flashowania przy niezgodnym układzie lub włączonych zabezpieczeniach. Konfigurację
eksportuj z panelu — eksport nie zawiera sekretów. Pełne kasowanie flash (`erase_flash`) usuwa konfigurację i hasło.

## GardenControl Server

Instalacja serwera (Docker Compose, Traefik, broker MQTT, kopie zapasowe): [SERVER.md](SERVER.md). Serwer nie jest
potrzebny do pracy sterownika ani do testów HIL-01…HIL-20.
