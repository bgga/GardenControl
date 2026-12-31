<p align="center">
  <img src="docs/images/logo.svg" alt="Logo GardenControl" width="128" height="128">
</p>

# GardenControl

Lokalny, autonomiczny sterownik nawadniania ogrodu na płytce **Waveshare ESP32-S3-ETH-8DI-8RO**:
- własny firmware ESP-IDF z panelem WWW, REST API i MQTT / Home Assistant;
- opcjonalny **GardenControl Server** do zarządzania wieloma sterownikami z jednego miejsca.

[![Licencja: Apache-2.0](https://img.shields.io/badge/licencja-Apache--2.0-blue)](LICENSE)
[![Sprzęt: HIL 0.6.0](https://img.shields.io/badge/sprz%C4%99t-HIL%200.6.0%20zaliczony-green)](docs/hil-reports/0.6.0.json)
[![ESP-IDF v5.5.6](https://img.shields.io/badge/ESP--IDF-v5.5.6-red)](https://github.com/espressif/esp-idf/tree/v5.5.6)
[![CI](https://github.com/bgga/GardenControl/actions/workflows/ci.yml/badge.svg)](https://github.com/bgga/GardenControl/actions/workflows/ci.yml)

> [!WARNING]
> **Wydanie stabilne firmware: 0.6.0 (2026-12-27); pierwsze wydanie stabilne: 0.4.0 (2026-12-13).**
> - Firmware przeszedł testy na komputerze (testy jednostkowe, sanitizery, symulacje awarii), w symulatorze i na
>   fizycznej płytce: bramka testów sprzętowych (HIL) zaliczona dla 0.4.0, 0.4.1, 0.5.0 i 0.6.0 (raporty
>   [0.4.0](docs/hil-reports/0.4.0.json), [0.4.1](docs/hil-reports/0.4.1.json),
>   [0.5.0](docs/hil-reports/0.5.0.json), [0.6.0](docs/hil-reports/0.6.0.json), [wyniki](docs/HARDWARE_VALIDATION.md#5-wyniki-z-płytki)).
> - Testy sprzętowe wykonano **bez obciążeń**: do przekaźników nie były podłączone elektrozawory, transformator
>   24 VAC ani instalacja wodna. Próba z wodą jeszcze się nie odbyła.
> - Przyjęte ograniczenia sprzętu: w trybie pobierania i przy awarii magistrali I2C przekaźnik zostaje włączony
>   (HIL-04, HIL-07), a po płytkim spadku napięcia pracujące przekaźniki włączają się na chwilę przed startem
>   firmware (HIL-28, ADR-050). Instalacja z wodą wymaga **niezależnego odcięcia zasilania zaworów**
>   ([SAFETY.md](docs/SAFETY.md)); zacznij od jednej sekcji pod nadzorem.
> - W 0.6.0 nie sprawdzono na płytce: odłączania przewodów RS485 i czujnika, zaniku zasilania modułu, dwóch modułów naraz, czujnika
>   innego niż ciśnienia i zwarcia przewodów wyświetlacza (ADR-062). Czujniki i wyświetlacz tylko informują.
> - Nowe wydania są najpierw *pre-release* `UNVERIFIED_HARDWARE`; stabilne stają się dopiero po własnym raporcie HIL.

**In English:** GardenControl is a local, autonomous garden irrigation controller for the Waveshare
ESP32-S3-ETH-8DI-8RO board. It has its own ESP-IDF firmware with a web panel, REST API and MQTT/Home Assistant
integration, plus an optional server (FastAPI + React PWA, Docker) to manage several controllers. Watering never
depends on the server, the network or the Internet. The current stable
firmware is 0.6.0 (2026-12-27; the first stable release was 0.4.0, 2026-12-13): it passed the hardware-in-the-loop gate
on the real board, tested without valves or other relay loads. A relay that is on stays on in ROM download mode and
during a relay-expander I2C failure, and relays that were on pulse briefly after a supply brownout, so an independent
valve power cut-off is required before connecting valves.
Documentation is in Polish; code and commit messages are in English. Licensed under Apache-2.0.

## Spis treści
- [Co potrafi](#co-potrafi)
- [Zrzuty ekranu](#zrzuty-ekranu)
- [Jak to działa](#jak-to-działa)
- [Podłączenie](#podłączenie)
- [Szybki start](#szybki-start)
- [Bezpieczeństwo](#bezpieczeństwo)
- [Stan projektu](#stan-projektu)
- [Dokumentacja](#dokumentacja)
- [Rozwój i licencja](#rozwój-i-licencja)

## Co potrafi

**Sterownik (firmware ESP32-S3)**
- **Sekcje i wyjścia:** 8 sekcji na przekaźnikach płytki, rozszerzenie przez Modbus RTU (RS485) jest
  eksperymentalne i poza zakresem wersji stabilnej (ADR-035): obrazy wydania są budowane bez niego, a na urządzeniu
  Modbus tylko monitoruje.
- **[Wyświetlacz OLED](docs/OLED.md) (od 0.6.0):** 128×64 przy sterowniku pokazuje podlewanie, alarmy, następny start i
  czujniki; ekrany wybierane w panelu, z podglądem na żywo (ADR-061).
- **[Przepływomierz](docs/FLOW_METER.md) (od 0.7.0, w przygotowaniu):** l/min i suma litrów z czujnika impulsowego na wejściu DI, kalibracja
  w panelu, encje w Home Assistant (ADR-063). Tylko pomiar, bez alarmów.
- **RS485 (od 0.6.0):** osobna zakładka w panelu: wyszukiwanie modułów, lista i bieżące
  odczyty modułu 8 wejść analogowych Waveshare, domyślnie wyłączone (ADR-052). Dodawanemu modułowi sterownik sam
  nadaje wolny adres (ADR-056).
- **Czujniki 4–20 mA (od 0.6.0, na płytce sprawdzony tylko czujnik ciśnienia):** ciśnienie wody (ADR-054) oraz wilgotność,
  temperatura i siła ssąca gleby, powietrze, wiatr, poziom wody, nasłonecznienie, prąd zaworów, EC, pH albo własna
  skala podana w panelu, bez kompilacji (ADR-057). Wykrywanie przerwanego przewodu, wygładzanie, alarmy progowe, encje
  w Home Assistant. Tylko informacja: odczyt nie steruje podlewaniem.
- **Programy:** kroki, dni tygodnia, wiele godzin startu, korekta procentowa; poprawna obsługa zmiany czasu (DST)
  bez nadrabiania pominiętych startów. Od 0.5.0 Cycle & Soak: podlewanie w krótszych cyklach z przerwą na
  wsiąkanie, z opcjonalnym przeplataniem sekcji (ADR-042); podlewanie co N dni, w dni parzyste lub nieparzyste
  i tylko w wybranej części roku (ADR-047); korekta miesięczna i osobna dla sekcji (ADR-048).
- **Tryby pracy:** rozbrojony, automatyczny, ręczny, serwis oraz zatrzask awarii. Po każdym starcie sterownik
  jest rozbrojony, a wszystkie wyjścia wyłączone. Opcjonalnie (od 0.5.0, domyślnie wyłączone) po zaniku zasilania
  wraca do poprzedniego trybu i dokańcza przerwane podlewanie, jeżeli przerwa była krótka (ADR-040).
- **Zabezpieczenia:** jedna sekcja naraz, przerwa między zaworami, twardy limit czasu włączenia, priorytetowy STOP
  (także przyciskiem), czujnik deszczu. Od 0.6.0 dłuższy deszcz przerywa też trwający program z harmonogramu
  (ADR-053). Od 0.5.0 także przycisk uzbrojenia (przytrzymanie 1 s, ADR-045).
- **Serwis i eksploatacja** (od 0.5.0): szybki test wszystkich sekcji jednym przyciskiem w trybie serwisowym
  (po 10 s, bez przerw, ADR-041); liczniki załączeń i czasu pracy przekaźników, zaworów i zaworu głównego
  (ADR-043).
- **Interfejsy:** lokalny panel WWW (PL/EN), REST API v1 z tokenami API, MQTT z automatycznym wykrywaniem
  w Home Assistant.
- **Dane, czas i sieć:** historia zdarzeń w pamięci flash, RTC i SNTP, Ethernet W5500; od 0.4.0 także Wi-Fi
  (WPA2/WPA3, z anteną zewnętrzną) jako drugie łącze albo zamiast Ethernetu.
- **Aktualizacja firmware z panelu albo z GardenControl Server** (od 0.4.0): tylko przy rozbrojonym sterowniku,
  z kontrolą obrazu i powrotem do poprzedniej wersji, jeśli nowa nie działa poprawnie. Serwer wysyła tylko obrazy
  z wydań GitHub zgodne z ich SHA256SUMS i tylko tokenem z uprawnieniem nadanym w panelu. Bez podpisu obrazów.
- **Sygnalizacja na płytce:** dioda RGB pokazuje stan (osobny kolor dla trybu rozbrojonego, ręcznego, serwisowego
  i automatu, podlewanie, awaria, STOP), opcjonalnie płynnie pulsuje; brzęczyk potwierdza STOP i uzbrojenie przyciskiem
  oraz alarmuje o awarii; jasność, cisza nocna i test z panelu. Tylko informacyjnie.
- **Status sprzętu w panelu** (od 0.4.1): „SPRZĘT ZWERYFIKOWANY” z numerem raportu, gdy build obejmuje zaliczony raport
  HIL (ADR-037, ADR-051).
- **Obraz `commissioning`** do testów płytki na stole: przekaźniki, wejścia, RTC, Ethernet, dioda i brzęczyk,
  testy restartów.

**GardenControl Server (opcjonalny, Docker)**
- **Sterowniki:** wiele naraz — wykrywanie przez MQTT, dodawanie z weryfikacją tożsamości, monitorowanie
  dostępności.
- **Sterowanie:** ręczne, polecenia z potwierdzeniem, STOP wszystkimi kanałami, edycja konfiguracji
  z wykrywaniem konfliktów.
- **Czujniki** (od serwera 0.6.0): bieżące odczyty ze sterownika, wykresy do roku wstecz, wartości osobno dla każdej
  pracującej sekcji (ADR-055) i edycja czujników (ADR-057).
- **Dane:** historia i statystyki zużycia wody oraz kosztów, kalendarz, mapa ogrodu (tylko informacja, bez
  sterowania), alarmy i powiadomienia (webhook).
- **Administracja:** użytkownicy z rolami, kopie zapasowe.
- **Aplikacja:** PWA na telefon, PL/EN, tryb jasny i ciemny; działa za Traefikiem.

**Narzędzia**
- **Symulator:** ten sam rdzeń co firmware, uruchamiany na komputerze bez płytki.
- **Pipeline GitHub Actions:** testy, analiza, skany bezpieczeństwa, wydania.
- **Instalator przeglądarkowy:** osobna strona na [GitHub Pages](https://bgga.github.io/GardenControl/)
  (ESP Web Tools), nie część serwera. Instalacja z wiersza poleceń: [docs/FIRST_FLASH.md](docs/FIRST_FLASH.md).

Jeszcze nie zaimplementowane: alarmy przepływu i litry na sekcję (sam odczyt przepływomierza od 0.7.0, z wodą niesprawdzony), karta microSD, podpis obrazów firmware, mDNS, TLS.

## Zrzuty ekranu

Wszystkie zrzuty pochodzą z **symulatora** (bez sprzętu). Statystyki pokazują przykładowe dane demonstracyjne.

**GardenControl Server — pulpit:** kafelki stanu, dwa sterowniki online, trwające podlewanie z odliczaniem, plan na dziś.

![Pulpit serwera](docs/images/server-dashboard.png)

| Sterownik w serwerze: stan, sekcje, programy, STOP | Telefon, tryb ciemny |
|---|---|
| <img src="docs/images/server-device.png" alt="Widok sterownika w serwerze" width="640"> | <img src="docs/images/server-mobile-dark.png" alt="Widok na telefonie w trybie ciemnym" width="240"> |

**Statystyki:** minuty podlewania, zużycie wody i koszt z 30 dni, z podziałem na sekcje (dane demonstracyjne).

![Statystyki](docs/images/server-stats.png)

| Lokalny panel WWW sterownika (działa bez serwera) | Instalator firmware w przeglądarce (ESP Web Tools, GitHub Pages) |
|---|---|
| <img src="docs/images/panel-dashboard.png" alt="Panel WWW sterownika" width="440"> | <img src="docs/images/installer.png" alt="Instalator ESP Web Tools" width="440"> |

**Wyświetlacz OLED przy sterowniku** (od 0.6.0, przykładowe dane): [wszystkie ekrany, podłączenie i obudowa](docs/OLED.md).

![Ekrany wyświetlacza OLED](docs/images/oled/overview.png)

## Jak to działa

![Sterownik podlewa sam, a serwer, broker MQTT i Home Assistant są opcjonalne](docs/images/how/system.svg)

- **Sterownik jest autonomiczny.** Harmonogramy, limity i zabezpieczenia działają lokalnie, także bez sieci,
  brokera, Home Assistant i serwera.
- **Serwer tylko pośredniczy.** Wysyła polecenia z potwierdzeniem, ale nie omija zabezpieczeń sterownika.
  O stanie wyjść zawsze decyduje sterownik.
- **Ten sam rdzeń C++ wszędzie.** Działa w firmware, w symulatorze i w testach, więc testy sprawdzają dokładnie tę
  logikę, która trafia do urządzenia.

**[Jak działa GardenControl](docs/HOW_IT_WORKS.md)** pokazuje na rysunkach tryby pracy, plan podlewania, Cycle & Soak, zabezpieczenia
i kolory diody. Szczegóły: [architektura hybrydowa](docs/HYBRID_ARCHITECTURE.md), [firmware](docs/ARCHITECTURE.md),
[protokół serwer ↔ sterownik](docs/PROTOCOL.md).

## Podłączenie

![Cała instalacja: zasilacz, transformator z wyłącznikiem i zawory, przyciski, przepływomierz, moduł RS485, router i wyświetlacz](docs/images/wiring/overview.svg)

**[Podłączenie sterownika](docs/WIRING.md)** prowadzi po kolei: zaciski, zasilanie, elektrozawory, przyciski, czujniki i pierwsze uruchomienie,
z rysunkiem do każdego kroku. Elektrozaworów i wody jeszcze nie sprawdzono na płytce.

## Szybki start

Wymagania: Linux x86_64, Python 3.13, Node 24 (tylko serwer/UI), Docker (opcjonalnie). Wszystko instaluje się
w katalogu projektu, bez `sudo`.

**1. Symulator i testy (bez płytki)**
```bash
scripts/setup-dev.sh          # środowiska z przypiętych plików blokad (cmake, ninja, broker testowy, serwer, UI)
scripts/test.sh --quick       # testy (pełne, z ASan/TSan: scripts/test.sh)
scripts/run-simulator.sh      # SYMULATOR: http://127.0.0.1:18080/ — kod konfiguracyjny pojawi się w konsoli
```

**2. Serwer z symulatorem w Dockerze**
```bash
GC_MQTT_HOST=sim-mqtt GC_MQTT_USERNAME= GC_MQTT_BASE_TOPICS=gardencontrol-sim \
  docker compose --profile sim up -d --build    # serwer: http://127.0.0.1:8088/
```
Konfiguracja, dodanie sterownika i instalacja produkcyjna: [docs/SERVER.md](docs/SERVER.md).

**3. Firmware**
```bash
scripts/setup-toolchain.sh    # ESP-IDF v5.5.6 lokalnie w .toolchain/ (jednorazowo)
scripts/build.sh              # obrazy controller + commissioning -> dist/<wersja>/ (nic nie flashuje)
```
Gotowe obrazy są w [wydaniach GitHub](https://github.com/bgga/GardenControl/releases) (wersja stabilna: *Latest*).
Instalacja: `FLASHING.md` w paczce wydania (esptool), krok po kroku w [docs/FIRST_FLASH.md](docs/FIRST_FLASH.md),
albo [instalator przeglądarkowy](https://bgga.github.io/GardenControl/). Kolejne aktualizacje: z panelu sterownika
albo z serwera. **Nowa płytka: najpierw obraz `commissioning` i testy na stole, bez podłączonych zaworów.**

## Bezpieczeństwo

Nadrzędne zasady ([SAFETY.md](docs/SAFETY.md)):
- po starcie i każdym restarcie wszystkie wyjścia są wyłączone, a sterownik rozbrojony (wyjątek po zaniku zasilania
  trzeba świadomie włączyć, ADR-040);
- naraz pracuje co najwyżej jedna sekcja, z twardym limitem czasu;
- STOP ma pierwszeństwo przed wszystkim;
- polecenie startu nigdy nie jest ponawiane automatycznie.

Znane ograniczenie sprzętowe (potwierdzone na płytce, HIL-04, HIL-07 i HIL-28): ekspander wyjść nie ma linii resetu
i trzyma stan przez restart procesora. Przekaźnik włączony przed resetem wyłącza się dopiero po starcie firmware,
a w trybie pobierania i przy awarii magistrali I2C nie wyłącza się wcale. Po płytkim spadku napięcia przekaźniki,
które pracowały, włączają się na chwilę, zanim firmware wystartuje. Dlatego **niezależny zawór główny lub
wyłącznik zasilania zaworów jest obowiązkowy**. Zgłaszanie podatności: [SECURITY.md](SECURITY.md).

## Stan projektu

| Wersja | Gdzie | Status |
|---|---|---|
| 0.6.0 | tag `v0.6.0`, wydanie *Latest* | **stabilna** — Promote 2026-12-27 ([raport](docs/hil-reports/0.6.0.json): testy na wersjach 0.6.0-rc, obraz sterownika sprawdzony na płytce), bez prób z wodą i bez prób z odłączaniem przewodów RS485 (ADR-062): RS485 i czujniki 4–20 mA, wyświetlacz OLED, deszcz przerywa program; panel pokazuje „SPRZĘT ZWERYFIKOWANY (HIL 0.6.0-rc.11)” (ADR-051) |
| 0.5.0 | tag `v0.5.0` | stabilna, zastąpiona przez 0.6.0 — Promote 2026-12-19 ([raport](docs/hil-reports/0.5.0.json): testy na wersjach 0.5.0-rc, obraz sterownika sprawdzony na płytce), bez prób z wodą; panel pokazuje „SPRZĘT ZWERYFIKOWANY (HIL 0.5.0-rc.7)” (ADR-051) |
| 0.5.0-rc.7 | tag `v0.5.0-rc.7`, *pre-release* | zastąpiona przez 0.5.0 — panel sterownika w stylu serwera (ADR-049); na płytce HIL-28…30 pass, ponad 37 h pracy bez restartu |
| 0.5.0-rc.6 | tag `v0.5.0-rc.6`, *pre-release* | zastąpiona przez 0.5.0-rc.7 — reguły dni podlewania, okres w roku, korekta miesięczna i sekcji (ADR-047/048); na płytce HIL-33 pass |
| 0.5.0-rc.5 | tag `v0.5.0-rc.5`, *pre-release* | zastąpiona przez 0.5.0-rc.6 — poprawka aktualizacji firmware przy włączonym MQTT (ADR-046); na płytce HIL-31 i HIL-32 pass, HIL-33 częściowo (z serwera) |
| 0.5.0-rc.4 | tag `v0.5.0-rc.4`, *pre-release* | zastąpiona przez 0.5.0-rc.5 — przycisk uzbrojenia i osobny kolor diody dla każdego trybu (ADR-045). **Aktualizacja z tej wersji wymaga wyłączenia MQTT na czas wysyłania** |
| 0.5.0-rc.3 | tag `v0.5.0-rc.3`, *pre-release* | zastąpiona przez 0.5.0-rc.4 — poprawka MQTT w czasie podlewania (ADR-044), HIL-31 pass. **Aktualizacja z tej wersji wymaga wyłączenia MQTT na czas wysyłania** |
| 0.5.0-rc.2 | tag `v0.5.0-rc.2`, *pre-release* | zastąpiona przez 0.5.0-rc.3 — szybki test sekcji, Cycle & Soak z przeplataniem sekcji, liczniki eksploatacyjne (ADR-041…043) |
| 0.5.0-rc.1 | tag `v0.5.0-rc.1`, *pre-release* | zastąpiona przez 0.5.0-rc.2 — opcjonalne uzbrojenie i wznowienie podlewania po zaniku zasilania (ADR-040, domyślnie wyłączone) |
| 0.4.3 | tag `v0.4.3`, *pre-release* | zastąpiona przez 0.5.0 — podstrony w zakładce System panelu sterownika |
| 0.4.2 | tag `v0.4.2`, *pre-release* | zastąpiona przez 0.4.3 — podstrony konfiguracji w panelu |
| 0.4.1 | tag `v0.4.1` | stabilna, zastąpiona przez 0.5.0 — Promote 2026-12-14 ([raport](docs/hil-reports/0.4.1.json): wyniki przeniesione z 0.4.0, obraz sterownika sprawdzony na płytce), bez prób z wodą; panel pokazuje „SPRZĘT ZWERYFIKOWANY (HIL 0.4.0)” (obraz zbudowany przed raportem 0.4.1) |
| 0.4.0 | tag `v0.4.0` | stabilna, zastąpiona przez 0.4.1 — bramka HIL zaliczona 2026-12-13 ([raport](docs/hil-reports/0.4.0.json)); panel pokazuje „SPRZĘT NIEZWERYFIKOWANY” (obraz zbudowany przed raportem) |
| 0.4.0-rc.1, 0.3.0-rc.1, 0.2.0 | tagi | wersje pośrednie z testów na płytce, zastąpione |

Tabela dotyczy firmware. GardenControl Server ma od 0.5.0 osobne wersje i wydania (`server/VERSION`, tagi
`server-vX.Y.Z`, [server/CHANGELOG.md](server/CHANGELOG.md), ADR-038); `master` zawiera serwer 0.6.0.

Bieżący stan, wyniki testów i ryzyka: [docs/STATUS.md](docs/STATUS.md). Plan: [docs/ROADMAP.md](docs/ROADMAP.md).
Zmiany: [CHANGELOG.md](CHANGELOG.md).

## Dokumentacja

Pełny indeks według odbiorcy: **[docs/README.md](docs/README.md)**. Najczęściej potrzebne:

| Chcę… | Dokument |
|---|---|
| podłączyć sterownik, zawory i czujniki | [WIRING.md](docs/WIRING.md) |
| zrozumieć, jak działa podlewanie | [HOW_IT_WORKS.md](docs/HOW_IT_WORKS.md) |
| zainstalować i obsługiwać serwer | [SERVER.md](docs/SERVER.md) |
| przetestować płytkę albo zobaczyć wyniki testów | [HARDWARE_VALIDATION.md](docs/HARDWARE_VALIDATION.md) |
| połączyć z Home Assistant / MQTT | [MQTT.md](docs/MQTT.md) |
| używać REST API | [API.md](docs/API.md) |
| zrozumieć architekturę | [HYBRID_ARCHITECTURE.md](docs/HYBRID_ARCHITECTURE.md), [ARCHITECTURE.md](docs/ARCHITECTURE.md) |
| podłączyć wyświetlacz OLED, wydrukować obudowę | [OLED.md](docs/OLED.md) |
| podłączyć i skalibrować przepływomierz | [FLOW_METER.md](docs/FLOW_METER.md) |
| uruchomić testy, CI, wydać wersję | [TESTING.md](docs/TESTING.md), [CI_CD.md](docs/CI_CD.md) |

## Rozwój i licencja

- **Rozwój:** [CONTRIBUTING.md](CONTRIBUTING.md) opisuje środowisko, testy i zasady. Projekt jest rozwijany
  z pomocą Claude Code — [docs/development/AI_WORKFLOW.md](docs/development/AI_WORKFLOW.md).
- **Licencja:** [Apache License 2.0](LICENSE). Dołączony kod firm trzecich zachowuje własne licencje
  (cJSON — MIT, ikony Lucide — ISC/MIT, [`REUSE.toml`](REUSE.toml)). Licencje komponentów w obrazach firmware opisuje
  `THIRD_PARTY_NOTICES.md` w każdym wydaniu.
- **Gwarancja:** oprogramowanie jest dostarczane „tak jak jest”, bez gwarancji (sekcje 7–8 licencji). Sterowanie
  wodą wymaga niezależnego zabezpieczenia hydraulicznego.
