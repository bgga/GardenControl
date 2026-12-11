# Pierwsze wgranie firmware na płytkę

Instrukcja dla Waveshare ESP32-S3-ETH-8DI-8RO (bez PoE), wersja do testów sprzętowych **0.2.0** (tag `v0.2.0`).
Firmware nie był jeszcze uruchomiony na płytce (UNVERIFIED_HARDWARE). Pierwsze wgranie to obraz **commissioning**:
narzędzie do testów stołowych, które nigdy nie podlewa samo. Obraz sterownika (`controller`) wgrywasz dopiero
po zaliczeniu testów z [HARDWARE_VALIDATION.md](HARDWARE_VALIDATION.md).

> **Bez obciążeń.** Do przekaźników nie może być nic podłączone: żadnych zaworów, transformatora 24 VAC ani pompy.
> Przekaźnik może pozostać włączony podczas restartu procesora (ryzyko HW-1), a tego jeszcze nikt nie zmierzył.

## 1. Co przygotować

- Płytkę i kabel USB-C **do transmisji danych** (kabel tylko do ładowania nie wystarczy).
- Komputer, do którego podłączysz płytkę: Linux, Windows albo macOS z Pythonem 3.9 lub nowszym. Wgrywa się z komputera,
  do którego płytka jest fizycznie podłączona.
- Zasilanie: przy pierwszym wgraniu tylko z USB-C. Nie podłączaj jednocześnie zasilacza 7–36 V do zacisków
  (producent nie opisuje pracy z dwoma źródłami naraz).
- Pliki firmware: katalog `dist/0.2.0/` (obraz `commissioning`, później `controller`, `SHA256SUMS`, `FLASHING.md`).
  Leży na komputerze, na którym budowano projekt (Git go nie przechowuje). Skopiuj go na komputer z płytką, np.:

  ```bash
  scp -r <użytkownik>@<komputer-z-repozytorium>:<ścieżka-do-repo>/dist/0.2.0 ./gardencontrol-0.2.0
  ```

  Ten sam katalog odtworzysz z tagu: `git checkout v0.2.0 && scripts/setup-toolchain.sh && scripts/build.sh`.
  Build jest odtwarzalny, więc obrazy wyjdą bajtowo takie same.

## 2. esptool

Ta sama wersja co w ESP-IDF projektu (4.14.0), więc komendy z `FLASHING.md` działają bez zmian:

```bash
python3 -m venv ~/esptool-venv
~/esptool-venv/bin/pip install "esptool==4.14.0"
alias esptool="$HOME/esptool-venv/bin/python -m esptool"
```

Windows (PowerShell): `py -m venv esptool-venv`, potem `esptool-venv\Scripts\pip install "esptool==4.14.0"`.
W komendach poniżej zamiast `esptool` wpisuj `esptool-venv\Scripts\python -m esptool`.

## 3. Sprawdzenie plików

W katalogu z plikami:

```bash
cd gardencontrol-0.2.0
sha256sum -c SHA256SUMS          # wszystkie linie: OK / DOBRZE
```

Windows: `Get-FileHash commissioning\gardencontrol-commissioning-0.2.0.bin` i porównaj ręcznie z `SHA256SUMS`.
Jeśli jakaś suma się nie zgadza, nie wgrywaj.

## 4. Port

Podłącz płytkę i znajdź jej port:

- **Linux:** `ls -l /dev/serial/by-id/`. Zwykle `/dev/ttyACM0` (wbudowany USB ESP32-S3) albo `/dev/ttyUSB0` (mostek
  USB-UART). Brak dostępu? Użytkownik musi być w grupie `dialout` (`sudo usermod -aG dialout $USER`, potem
  wyloguj się i zaloguj).
- **Windows:** Menedżer urządzeń → Porty (COM i LPT) → np. `COM5`.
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

Cała pamięć 16 MB, trwa kilka minut:

```bash
esptool --chip esp32s3 -p PORT -b 460800 read_flash 0 0x1000000 fabryczny-flash.bin
sha256sum fabryczny-flash.bin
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
  0x29000 commissioning/ota_data_initial.bin 0x30000 commissioning/gardencontrol-commissioning-0.2.0.bin
```

Na końcu esptool pisze `Hash of data verified` dla każdego pliku i restartuje płytkę.

## 9. Konsola i pierwsze testy

Konsola przez USB (`pyserial` instaluje się razem z esptool, wyjście: `Ctrl+]`):

```bash
~/esptool-venv/bin/python -m serial.tools.miniterm --dtr 0 --rts 0 PORT 115200
```

Po starcie zobaczysz `*** GardenControl COMMISSIONING firmware - DISARMED, no schedules, no remote control ***`.
Jeśli po otwarciu konsoli płytka się restartuje albo zatrzymuje w bootloaderze, naciśnij **RESET**. Potem wpisz:

| Polecenie | Co sprawdza | Oczekiwane |
|---|---|---|
| `info` | wersja, układ, przyczyna resetu, peryferia | `GardenControl COMMISSIONING firmware 0.2.0`, `flash=16777216 bytes` |
| `i2c_scan` | ekspander przekaźników i zegar | adresy `0x20` (TCA9554) i `0x51` (PCF85063) |
| `relays` | stan wszystkich przekaźników | wszystkie **OFF** |
| `di` | wejścia DI1–DI8 | stan wejść |
| `rtc` | zegar | odczyt czasu |
| `eth` | Ethernet (podłącz kabel LAN) | link i adres z DHCP |
| `led 40 0 0`, `led 0 40 0`, `led 0 0 40`, `led off` | dioda stanu (od 0.3.0, HIL-24) | kolejno czerwona, zielona, niebieska, zgaszona — zapisz kolor, który **widzisz** |
| `beep`, `beep 200 1000`, `beep 200 4000` | brzęczyk (od 0.3.0, HIL-25) | krótki dźwięk; zapisz, która częstotliwość brzmi najlepiej |

Dalej postępuj według checklisty [HARDWARE_VALIDATION.md](HARDWARE_VALIDATION.md) (HIL-03…HIL-20; dla firmware 0.3.0 także HIL-21…HIL-25), np.
`relay_pulse 1 1000 CONFIRM` (przekaźnik 1 na sekundę) z miernikiem na stykach COM–NO. Wyniki zapisuj tylko
z faktycznych pomiarów. Te same testy może poprowadzić Claude Code według
[development/PROMPT_HARDWARE.md](development/PROMPT_HARDWARE.md). Płytka musi być wtedy podłączona przez USB do
komputera, na którym działa sesja; w maszynie wirtualnej potrzebne jest przekazanie urządzenia USB.

## 10. Powrót do fabrycznego firmware

```bash
esptool --chip esp32s3 -p PORT -b 460800 write_flash 0 fabryczny-flash.bin
```

## 11. Obraz sterownika (dopiero po zaliczeniu testów)

1. Wgraj go komendą z `FLASHING.md` (rozdz. 2): ta sama co w kroku 8, tylko z katalogu `controller/`. NVS nie trzeba
   czyścić ponownie.
2. Przy pierwszym starcie konsola USB wypisuje `SETUP CODE: XXXXX-XXXXX`. Kod jest ważny 30 minut.
3. Otwórz `http://<adres-płytki>/`. Adres podaje router albo konsola.
4. Ustaw hasło administratora, potem strefę czasową, sekcje i limity.
5. Sterownik zawsze startuje **rozbrojony** i niczego nie uruchamia sam.
6. Zawory podłączaj dopiero po sprawdzeniu instalacji elektrycznej i hydraulicznej. Zacznij od jednej sekcji
   pod nadzorem ([DEPLOYMENT.md](DEPLOYMENT.md), „Pierwsze uruchomienie płytki”).
