# Pierwsze wgranie firmware na płytkę

Instrukcja dla Waveshare ESP32-S3-ETH-8DI-8RO (bez PoE; napis na PCB „ESP32-S3-POE-ETH-8DI-8RO”, moduł PoE
niewlutowany). Przykłady używają plików wydania stabilnego 0.6.0; dla innej wersji zamień numer w nazwach plików,
adresy są te same. Procedurę przeszła płytka 2026-12-12/13 z Windows 11 (wyniki:
[HARDWARE_VALIDATION.md](HARDWARE_VALIDATION.md), rozdz. 5; raporty HIL w `hil-reports/`). Bez wiersza
poleceń: [instalator przeglądarkowy](https://bgga.github.io/GardenControl/) (Chrome lub Edge). Pierwsze wgranie to obraz **commissioning**:
narzędzie do testów stołowych, które nigdy nie podlewa samo. Obraz sterownika (`controller`) wgrywasz dopiero
po zaliczeniu testów z [HARDWARE_VALIDATION.md](HARDWARE_VALIDATION.md).

> **Bez obciążeń.** Do przekaźników nie może być nic podłączone: żadnych zaworów, transformatora 24 VAC ani pompy.
> Przekaźnik włączony przed resetem zostaje włączony do startu firmware, a w trybie pobierania (BOOT + RESET, także
> wywołanym przez esptool) — bez końca (HIL-04, ADR-031). Przed każdym wgrywaniem: STOP i odcięcie zasilania zaworów.

Ta instrukcja obejmuje kroki 1–4 z rysunku. Dalsze opisuje [WIRING.md](WIRING.md).

![Osiem kroków: sama płytka, kopia fabryczna, obraz testowy, obraz sterownika, zasilacz, ustawienia, próba na sucho, jedna sekcja z wodą](images/how/first-start.svg)

## 1. Co przygotować

- Płytkę i kabel USB-C **do transmisji danych** (kabel tylko do ładowania nie wystarczy).
- Komputer, do którego podłączysz płytkę: Linux, Windows albo macOS z Pythonem 3.9 lub nowszym. Wgrywa się z komputera,
  do którego płytka jest fizycznie podłączona.
- Zasilanie: przy pierwszym wgraniu tylko z USB-C. Nie podłączaj jednocześnie zasilacza 7–36 V do zacisków
  (producent nie opisuje pracy z dwoma źródłami naraz).
- Pliki firmware: paczka `gardencontrol-firmware-0.6.0.zip` z [wydania GitHub](https://github.com/bgga/GardenControl/releases/tag/v0.6.0)
  (obraz `commissioning`, później `controller`, `SHA256SUMS`, `FLASHING.md`). Rozpakuj ją na komputerze z płytką;
  powstanie katalog `gardencontrol-firmware-0.6.0`.

  Ten sam katalog zbudujesz sam z tagu: `git checkout v0.6.0 && scripts/setup-toolchain.sh && scripts/build.sh`
  (wynik w `dist/0.6.0/`). Build jest odtwarzalny, więc obrazy wyjdą bajtowo takie same jak w wydaniu.

## 2. esptool

Ta sama wersja co w ESP-IDF projektu (4.14.0), więc komendy z `FLASHING.md` działają bez zmian:

```bash
python3 -m venv ~/esptool-venv
~/esptool-venv/bin/pip install "esptool==4.14.0"
alias esptool="$HOME/esptool-venv/bin/python -m esptool"
```

Do konsoli (rozdz. 9) w tym samym środowisku instalujesz monitor Espressif, tej samej wersji co w ESP-IDF projektu:

```bash
~/esptool-venv/bin/pip install "esp-idf-monitor==1.11.0"
```

**Windows 11 (PowerShell, sprawdzone 2026-12-12):**

```powershell
mkdir C:\GardenControl; cd C:\GardenControl
py -m venv esptool-venv
.\esptool-venv\Scripts\python -m pip install "esptool==4.14.0" "esp-idf-monitor==1.11.0"
function esptool { & C:\GardenControl\esptool-venv\Scripts\python.exe -m esptool @args }
esptool version
```

- Funkcja `esptool` działa do zamknięcia okna. Po ponownym otwarciu wpisz ją jeszcze raz.
- PowerShell zamienia `16MB` w argumencie na liczbę 16777216. W poleceniach `write_flash` pisz `--flash_size "16MB"`
  w cudzysłowie. Adresy szesnastkowe (`0x9000`) zamieniają się na liczby dziesiętne, co esptool przyjmuje.
- Pliki z komputera z repozytorium skopiujesz wbudowanym w Windows 11 `scp` (składnia jak wyżej).

## 3. Sprawdzenie plików

W katalogu z plikami:

```bash
cd gardencontrol-firmware-0.6.0
sha256sum -c SHA256SUMS          # wszystkie linie: OK / DOBRZE
```

Windows (PowerShell), wszystkie linie naraz:

```powershell
Get-Content SHA256SUMS | ForEach-Object { $h, $f = $_ -split '\s+', 2; if ((Get-FileHash $f).Hash -eq $h) { "OK    $f" } else { "BLAD  $f" } }
```

Jeśli jakaś suma się nie zgadza, nie wgrywaj.

## 4. Port

Podłącz płytkę i znajdź jej port:

- **Linux:** `ls -l /dev/serial/by-id/`. Zwykle `/dev/ttyACM0` (wbudowany USB ESP32-S3) albo `/dev/ttyUSB0` (mostek
  USB-UART). Brak dostępu? Użytkownik musi być w grupie `dialout` (`sudo usermod -aG dialout $USER`, potem
  wyloguj się i zaloguj).
- **Windows:** Menedżer urządzeń → Porty (COM i LPT) → np. `COM5`. W PowerShell:
  `Get-PnpDevice -Class Ports -PresentOnly | Format-Table -AutoSize FriendlyName, InstanceId` — płytka to wpis
  z `VID_303A` (Espressif, USB-Serial/JTAG). Ustaw `$PORT = "COM5"` i wpisuj `-p $PORT`. Żółty wpis
  „USB JTAG/serial debug unit” w „Inne urządzenia” to interfejs JTAG, nie przeszkadza.
- **macOS:** `ls /dev/cu.usbmodem* /dev/cu.usbserial*`.

Dalej `PORT` oznacza ten port.

## 5. Identyfikacja i zabezpieczenia (HIL-01)

```bash
esptool --chip esp32s3 -p PORT chip_id
esptool --chip esp32s3 -p PORT flash_id
esptool --chip esp32s3 -p PORT get_security_info
```

- Oczekiwane: `ESP32-S3`, flash **16 MB**. Zapisz cały wynik do raportu.
- Jeśli `get_security_info` pokazuje włączone szyfrowanie flash albo Secure Boot, **przerwij**. Nie kasuj i nie
  wgrywaj niczego, tylko opisz stan w raporcie.
- Jeśli esptool nie może się połączyć, wejdź ręcznie w tryb pobierania: przytrzymaj **BOOT**, naciśnij i puść
  **RESET**, puść **BOOT**, a potem powtórz komendę.

## 6. Kopia fabrycznego firmware (HIL-02)

Cała pamięć 16 MB, odczytana dwa razy. Kopia jest pewna tylko wtedy, gdy oba odczyty mają ten sam SHA-256.
Jeden odczyt przez USB-Serial/JTAG trwa około 6,5 minuty (zmierzone: 384 s):

```bash
esptool --chip esp32s3 -p PORT -b 460800 read_flash 0 0x1000000 fabryczny-flash-1.bin
esptool --chip esp32s3 -p PORT -b 460800 read_flash 0 0x1000000 fabryczny-flash-2.bin
sha256sum fabryczny-flash-1.bin fabryczny-flash-2.bin     # Windows: Get-FileHash fabryczny-flash-1.bin, fabryczny-flash-2.bin
```

Przechowuj ją prywatnie, poza repozytorium, bo może zawierać dane fabrycznego firmware. Dzięki niej zawsze możesz
wrócić do stanu z pudełka (rozdz. 10).

## 7. Wyczyszczenie NVS

Pozostałości fabrycznego firmware w NVS nie mogą zostać odczytane jako konfiguracja GardenControl. Adres i rozmiar
pochodzą z `partitions.csv` (`nvs 0x9000, 0x20000`):

```bash
esptool --chip esp32s3 -p PORT erase_region 0x9000 0x20000
```

Nie używaj `erase_flash`: kasuje całą pamięć, a nie jest potrzebny.

## 8. Wgranie obrazu commissioning

W katalogu z plikami (komenda z `FLASHING.md`):

```bash
esptool --chip esp32s3 -p PORT -b 460800 --before default_reset --after hard_reset write_flash \
  --flash_mode dio --flash_size 16MB --flash_freq 80m \
  0x0 commissioning/bootloader.bin 0x8000 commissioning/partition-table.bin \
  0x29000 commissioning/ota_data_initial.bin 0x30000 commissioning/gardencontrol-commissioning-0.6.0.bin
```

Na końcu esptool pisze `Hash of data verified` dla każdego pliku i restartuje płytkę.

Windows (PowerShell): całe polecenie w jednej linii, bez `\`, z `--flash_size "16MB"` w cudzysłowie (rozdz. 2)
i ścieżkami `commissioning\...`.

## 9. Konsola i pierwsze testy

Konsola przez USB, monitor Espressif z rozdz. 2 (wyjście: `Ctrl+]`):

```bash
~/esptool-venv/bin/python -m esp_idf_monitor --target esp32s3 -p PORT
```

Windows: `C:\GardenControl\esptool-venv\Scripts\python -m esp_idf_monitor --target esp32s3 -p $PORT`.

- Monitor przy starcie resetuje płytkę, więc widać cały log od bootloadera.
- USB jest wbudowane w ESP32-S3. Każdy reset (przycisk RESET, `reboot`, `reset_test`) odłącza urządzenie od
  komputera. Monitor czeka (`Waiting for the device to reconnect`) i łączy się sam.
- Zwykłe terminale tego nie potrafią. `miniterm` na Windows kończy się wtedy błędem
  `ClearCommError failed (PermissionError(13, …))`.
- Na Windows 11 (2026-12-12) monitor po RESET nie zawsze wraca: kropki po `Waiting for the device to reconnect`
  lecą bez końca. Wtedy zamknij go (`Ctrl+]`, a jeśli nie reaguje, zamknij okno) i uruchom ponownie z `--no-reset`.
  Bez tej opcji monitor sam zrestartuje płytkę i zmieni stan, który chcesz odczytać.
- Ostrzeżenie o braku pliku ELF można zignorować. Backtrace z ewentualnego błędu odkodujesz plikiem `.elf` z `dist/`.

Po starcie zobaczysz `*** GardenControl COMMISSIONING firmware - DISARMED, no schedules, no remote control ***`. Wpisz:

| Polecenie | Co sprawdza | Oczekiwane |
|---|---|---|
| `info` | wersja, układ, przyczyna resetu, peryferia | `GardenControl COMMISSIONING firmware 0.6.0`, `flash=16777216 bytes`; linia `status: board HIL validated (report 0.6.0-rc.11)` (od 0.4.1, numer raportu zależy od wersji) |
| `i2c_scan` | ekspander przekaźników i zegar | adresy `0x20` (TCA9554) i `0x51` (PCF85063) |
| `relays` | stan wszystkich przekaźników | wszystkie **OFF** |
| `di` | wejścia DI1–DI8 | stan wejść |
| `rtc` | zegar | odczyt czasu |
| `eth` | Ethernet (podłącz kabel LAN) | link i adres z DHCP |
| `led 40 0 0`, `led 0 40 0`, `led 0 0 40`, `led off` | dioda stanu (od 0.3.0, HIL-24) | kolejno czerwona, zielona, niebieska, zgaszona — zapisz kolor, który **widzisz** |
| `oled sh1106`, `oled ssd1306`, `oled off` | wyświetlacz OLED na osobnej magistrali I2C (od 0.6.0, HIL-39; podłączenie w [HARDWARE.md](HARDWARE.md)) | napis i ramka przy wszystkich czterech krawędziach; obraz przesunięty lub ucięty = drugi układ. Adres w odpowiedzi |
| `pulses 2 20` | impulsy przepływomierza na wejściu DI2 przez 20 s (od 0.7.0, HIL-40; podłączenie w [HARDWARE.md](HARDWARE.md)) | przy obracającej się turbince liczba rośnie, bez ruchu stoi |
| `beep`, `beep 200 1000`, `beep 200 4000` | brzęczyk (od 0.3.0, HIL-25) | krótki dźwięk; zapisz, która częstotliwość brzmi najlepiej |
| `wifi_scan` (z anteną na U.FL) | radio Wi-Fi i antena (od 0.4.0, HIL-27) | lista sieci z RSSI; Twoja sieć powyżej −70 dBm. Tylko skanowanie, bez łączenia |
| `info` → linia `psram` | PSRAM (od 0.4.0, HIL-27) | `psram size=` około 8 MB |

Dalej postępuj według checklisty [HARDWARE_VALIDATION.md](HARDWARE_VALIDATION.md) (HIL-03…HIL-20; dla firmware 0.3.0 także HIL-21…HIL-25, dla 0.4.0 HIL-26 i HIL-27, dla 0.5.0 HIL-28…HIL-33, dla 0.6.0 HIL-34…HIL-39, dla 0.7.0 HIL-40), np.
`relay_pulse 1 1000 CONFIRM` (przekaźnik 1 na sekundę) z miernikiem na stykach COM–NO. Wyniki zapisuj tylko
z faktycznych pomiarów. Te same testy może poprowadzić Claude Code według
[development/PROMPT_HARDWARE.md](development/PROMPT_HARDWARE.md). Płytka musi być wtedy podłączona przez USB do
komputera, na którym działa sesja; w maszynie wirtualnej potrzebne jest przekazanie urządzenia USB.

## 10. Powrót do fabrycznego firmware

```bash
esptool --chip esp32s3 -p PORT -b 460800 write_flash 0 fabryczny-flash-1.bin
```

## 11. Obraz sterownika (dopiero po zaliczeniu testów)

1. Wgraj go komendą z `FLASHING.md` (rozdz. 2): ta sama co w kroku 8, tylko z katalogu `controller/`. NVS nie trzeba
   czyścić ponownie.
2. Przy pierwszym starcie konsola USB wypisuje `SETUP CODE: XXXXX-XXXXX`. Kod jest ważny 30 minut.
3. Otwórz `http://<adres-płytki>/`. Adres podaje router albo konsola.
4. Ustaw hasło administratora, potem strefę czasową, sekcje i limity.
5. Sterownik zawsze startuje **rozbrojony** i niczego nie uruchamia sam.
6. Kolejne wersje wgrywasz bez USB: panel sterownika (System → Aktualizacja firmware, plik `.bin` z wydania i jego
   SHA-256 z `SHA256SUMS`) albo GardenControl Server ([SERVER.md](SERVER.md)). Konfiguracja zostaje.
7. Zawory podłączaj dopiero po sprawdzeniu instalacji elektrycznej i hydraulicznej. Zacznij od jednej sekcji
   pod nadzorem ([DEPLOYMENT.md](DEPLOYMENT.md), „Pierwsze uruchomienie płytki”).
