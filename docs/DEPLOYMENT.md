# Build, symulator i wdrożenie

## Serwer developerski
- Dedykowany katalog, zwykły użytkownik bez sudo; preferowana odizolowana VM lub rootless Docker. Nie zmieniaj istniejących usług Home Assistant, MQTT, Traefik ani innych kontenerów. Żadnego privileged ani montowania Docker socket.
- Ustal architekturę hosta i dostępne narzędzia. Przypnij obraz ESP-IDF (tag i digest jeśli możliwy) lub wersję toolchainu. Dokumentuj komendy i wymagania. Nie zakładaj instalacji Docker/ESP-IDF przed sprawdzeniem.
- Dostarcz `scripts/build.sh`, `scripts/test.sh`, `scripts/run-simulator.sh` albo równoważne jednoznaczne komendy. Standardowy ESP-IDF flow: `idf.py set-target esp32s3`, `idf.py build` (w odpowiednim aktywnym środowisku). Oddziel konfiguracje normalną i commissioning.
- Symulator: localhost domyślnie, testowy broker tylko na localhost/izolowanej sieci; dostęp z komputera przez tunel SSH np. `ssh -L 8080:127.0.0.1:8080 user@server` po potwierdzeniu faktycznego portu. Brak kontaktu z prawdziwym HA, urządzeniami i zaworami. Dane i status SIMULATOR jasno widoczne.
- Wygeneruj folder `dist/` zawierający rzeczywiste binaria, manifest flash wyciągnięty z builda (adresy/rozmiary, parametry), SHA256, wersję, instrukcję dla Linux/Windows, ewentualnie merged binary wygenerowane oficjalnym narzędziem. Nie zgaduj offsetów. Jeżeli build się nie udał, brak plików oznacz w raporcie.

## Pierwsze uruchomienie sprzętu
1. Odłącz wszystkie elektrozawory i urządzenia wykonawcze. Sprawdź model/revision, zasilanie i instrukcję Waveshare. Upewnij się, że nie zasilasz płytki jednocześnie przez niezweryfikowane źródła.
2. Zidentyfikuj port szeregowy lokalnie (`ls -l /dev/serial/by-id/` na Linux lub Menedżer urządzeń na Windows). Jeżeli serwer nie ma fizycznie USB, flash z komputera z dostępem do płytki; samo SSH nie przenosi automatycznie USB.
3. Odczytaj chip/flash/security info komendami zgodnymi z faktyczną wersją esptool (`esptool --help`). Wykonaj kopię całej Flash tylko gdy zabezpieczenia pozwalają i rozmiar potwierdzony. Kopię przechowuj prywatnie, może zawierać dane uwierzytelniające. Sprawdź sumę SHA256 i rozmiar. Nie kasuj Flash i nie zmieniaj eFuse w ciemno.
4. Po zgodzie użytkownika flash commissioning, korzystając z wygenerowanego manifestu albo `idf.py -p <PORT> flash monitor` dla właściwego profilu. Sprawdź log, wyjścia, I2C, RTC, DI, W5500 itd. według TESTING. Najpierw testy bez wody.
5. Po zaliczeniu testów flash docelowy firmware, wciąż rozbrojony. Sprawdź LAN, ustaw unikalne hasło, strefę Europe/Warsaw, sekcje i ograniczenia. Testowy MQTT najpierw, rzeczywisty broker dopiero po zgodzie i z odrębnym kontem/ACL.
6. Uruchom rzeczywiste zawory dopiero po weryfikacji zabezpieczeń instalacji i świadomym dopuszczeniu. Na początku pojedyncza sekcja i nadzór. Automatyka na końcu.

Wydania i instalator przeglądarkowy (ESP Web Tools, GitHub Pages): `docs/CI_CD.md`. Wszystkie wydania przed HIL są pre-release `UNVERIFIED_HARDWARE`.

## Recovery
Udokumentuj wejście w bootloader dla konkretnego modelu. Jeśli firmware nie startuje: odłącz obciążenia, zachowaj log, wróć do commissioning lub prawidłowej kopii fabrycznej zgodnie ze stanem zabezpieczeń. Nie wymuszaj erase/flash przy niezgodnym chipie lub zabezpieczeniach. Zawsze miej lokalny dostęp USB i kopię konfiguracji bez udostępniania sekretów.

## GardenControl Server
Instalacja serwera (Docker Compose, Traefik, broker, kopie): `docs/SERVER.md`. Serwer nie jest potrzebny do pracy sterownika ani do testów HIL-01…HIL-20.
