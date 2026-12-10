# Status projektu GardenControl

Ostatnia aktualizacja: 2026-12-10 (sesja 1, przed dostawą płytki)
Status wydania: **W TRAKCIE** — brak buildów i testów.

## Plan sesji 1
| Faza | Zakres | Stan |
|---|---|---|
| 0 | Audyt źródeł, profil sprzętu, toolchain, ADR | w toku |
| 1 | Rdzeń: model, walidacja, silnik, SafeOutputs, scheduler, TZ, fake HAL, testy | do zrobienia |
| 2 | Adapter Waveshare (TCA9554, DI, PCF85063, W5500, NVS), build esp32s3, commissioning | do zrobienia |
| 3 | API/auth/konfiguracja, WWW, MQTT/HA | do zrobienia |
| 4 | Symulator, testy E2E, artefakty dist/, dokumentacja | do zrobienia |
| 5 | P1: historia, deszcz, Modbus fake | do zrobienia |

## Środowisko (sprawdzone 2026-12-10)
- Debian 13 x86_64, gcc/g++ 14.2.0, Python 3.13.5, make 4.4.1, Node 24 (nieużywany), ASan/UBSan/TSan dostępne.
- Brak systemowego cmake/ninja → `.venv` z `cmake==3.31.6`, `ninja==1.11.1.4`.
- ESP-IDF v5.5.6 w `.toolchain/esp-idf`, narzędzia w `.toolchain/espressif` (ADR-002).
- Docker rootful dostępny (grupa docker), na hoście działają inne kontenery — nieużywane/niemodyfikowane.
- Port 8080 zajęty na hoście → symulator domyślnie `127.0.0.1:18080`.
