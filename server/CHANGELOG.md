# Changelog — GardenControl Server

Format: [Keep a Changelog](https://keepachangelog.com/), wersjonowanie semantyczne. Serwer ma własną wersję
(`server/VERSION`) i wydania (tagi `server-vX.Y.Z`, `.github/workflows/release-server.yml`), niezależne od firmware
(ADR-038). Zmiany serwera do 0.4.3 włącznie są w [CHANGELOG.md](../CHANGELOG.md) (wydania łączone z firmware).

## [Unreleased]

## [0.6.1-rc.2] — 2026-12-31 — niewydana

### Zmienione
- Sekcja `flow` (przepływomierz, firmware 0.7.0, ADR-063) należy do sekcji, które zmienia tylko panel sterownika. Serwer przy przenoszeniu
  projektu konfiguracji bierze ją ze sterownika.

## [0.6.1-rc.1] — 2026-12-27 — niewydana

Bez zmian w działaniu serwera i wyglądzie interfejsu.

### Zależności interfejsu
- `lucide-react` 1.94.0, `typescript` 7.1.2, `vite` 8.4.4, `@types/react` 19.3.4 (PR-y Dependabota #70–#73, scalone razem). Ikony używane
  w interfejsie nie zmieniły się.

## [0.6.0] — 2026-12-27

Kod taki sam jak w 0.6.0-rc.4; zmienił się tylko numer wersji. Czujniki wymagają firmware 0.6.0, reszta działa też z 0.5.0.

### Najważniejsze zmiany od 0.5.0
Szczegóły w sekcjach 0.6.0-rc.1…rc.4 niżej.
- **Czujniki 4–20 mA:** odczyt na żywo, historia, wykresy i zestawienie według sekcji, alarmy, edycja z serwera (ADR-055, ADR-057).
- **STOP jest wysyłany zawsze**, także gdy serwer pokazuje sterownik jako offline.
- **Aktualizacja firmware:** serwer pokazuje wynik, a starsza wersja wymaga osobnego potwierdzenia (ADR-058).
- **Konfiguracja:** konflikt z porównaniem wersji zamiast utraty zmian (ADR-060).
- Poprawki po audycie całego projektu ([raport](../docs/AUDIT_0.6.0-rc.6.md)).

### Uwaga przy aktualizacji
- Baza z 0.5.0 przechodzi na schemat 4 i nie otworzy się w starszym serwerze. Przed aktualizacją zrób kopię (Ustawienia → Kopie).

## [0.6.0-rc.4] — 2026-12-23 — pre-release

Reszta poprawek serwera po audycie ([raport](../docs/AUDIT_0.6.0-rc.6.md), etapy 3–6). Baza zostaje w schemacie 4.

### Konfiguracja sterownika (ADR-060)
- Edycja nie przepada, gdy konfiguracja w sterowniku zmieni się w trakcie. Zapis tworzy projekt w konflikcie, z porównaniem wersji,
  a projekt w konflikcie da się dalej edytować (S-29).
- Projekt przeniesiony na nową wersję da się zastosować także po zmianie sieci, MQTT lub RS485 w panelu sterownika (S-8).
- Korekta pogodowa nie zastępuje projektu opartego na starszej konfiguracji i mówi, które sterowniki pominęła (S-12).
- Projekt jest wysyłany raz, a zmian z tego czasu nie gubi (S-14).

### Aktualizacja firmware
- Serwer pokazuje, czy sterownik zatwierdził nową wersję, wrócił do poprzedniej czy milczy, i wysyła o tym powiadomienie (S-17).
- Dwa kliknięcia nie uruchamiają dwóch wysłań (S-15).

### Kopie zapasowe
- Nieudana kopia nie zostawia pliku i nie wypiera dobrych (S-13). Kopia sprzed odtworzenia zawiera ostatnie zapisy (S-19).

### Interfejs
- Karta otwarta przed aktualizacją serwera pokazuje komunikat zamiast pustej strony, a nawigacja i STOP zostają (S-9).
- Gdy danych nie da się wczytać, widać to razem z przyciskiem „Spróbuj ponownie”, a po powrocie połączenia wczytują się same. Wykres
  i historia nie pokazują już danych innego czujnika lub filtra (S-29).
- Lista alarmów odświeża się po każdej zmianie, także bez MQTT (S-28).

### Naprawiono
- Długie wykresy i statystyki nie zatrzymują reszty serwera (S-22). Zbyt wolna przeglądarka łączy się od nowa, zamiast stać
  z nieaktualnym obrazem (S-20).
- Usunięty sterownik nie wraca na listę (S-21). Lokalny STOP kończy ostrzeżenie o rozbieżności (S-23). Nowy token z pustą nazwą nie
  kasuje nazwy sterownika (S-27).
- Nieudany zapis do bazy nie blokuje następnych (S-25). Nietypowe dane dają błąd 4xx zamiast 500, a pogoda wczytuje się od razu po starcie
  hosta (S-30).
- Reguły dołączonego brokera obejmują encje czujników (S-10). Sprawdzone na Mosquitto 2.0.23. Działają po restarcie brokera.
- `GC_BACKUP_KEEP`, `GC_SYNC_PERIOD_S` i `GC_RELEASES_REPO` z `.env` działają w Dockerze (S-26).

## [0.6.0-rc.3] — niewydana osobno, zmiany są w 0.6.0-rc.4

Poprawki po audycie całego projektu ([raport](../docs/AUDIT_0.6.0-rc.6.md)). Baza zostaje w schemacie 4, firmware bez wymagań.

### Bezpieczeństwo podlewania
- **STOP jest wysyłany zawsze**, także gdy serwer pokazuje sterownik jako offline (S-2). „STOP wszystkie” obejmuje wszystkie
  sterowniki i wymienia te, które nie potwierdziły.
- **Alarm, który wrócił po restarcie sterownika, znowu powiadamia** (S-1). Wcześniej serwer brał go za stary i milczał.
- **Starsza wersja firmware nie jest już proponowana** i wymaga osobnego potwierdzenia (S-7, ADR-058).

### Naprawiono
- Błąd zapisu, na przykład pełny dysk, nie kończy już odpytywania i nadzoru. Serwer ponawia próby, a `/api/health` zwraca wtedy
  503 `background_failed` (S-4).
- Alarm „sterownik offline” znika także wtedy, gdy przerwa zaczęła się przed restartem serwera (S-5).
- Jedna zgubiona odpowiedź REST nie jest już awarią, przerwę widać po 15 s (S-18). Wysyłanie firmware nie wywołuje alarmu
  offline (S-16).
- Polecenie bez potwierdzenia z brokera nie jest już oznaczane jako „nie wysłano”, jeśli sterownik mógł je dostać (S-11).
- Restart sterownika widziany tylko przez REST jest zapamiętywany (S-24, część).

### Bezpieczeństwo serwera
- Limit 1 MiB obejmuje też `POST /api/firmware/import`. Wcześniej bez logowania można było zająć tą drogą pamięć serwera (S-3).
- Adresy żądań HTTP, a z nimi sekret webhooka, nie trafiają już do logu (S-6).

## [0.6.0-rc.2] — 2026-12-19 — pre-release

### Dodano
- **Dowolne czujniki 4–20 mA (ADR-057, firmware od 0.6.0-rc.5):** odczyty, alarmy progowe, wykresy i zestawienia w jednostce czujnika,
  przypisane sekcje obok sekcji pracującej w chwili pomiaru.
- Edycja czujników: Konfiguracja → Zmień konfigurację → Czujniki. Błędy są pokazywane już przy zapisie projektu.

### Zmieniono
- Po zmianie rodzaju czujnika lub jednostki powstaje osobna seria danych, starszą można wybrać nad wykresem.
- Powiadomienie o alarmie czujnika podaje jego numer i nazwę.

### Uwaga przy aktualizacji
- Baza przechodzi na schemat 4 i nie otworzy się w starszym serwerze. Zapisane ciśnienie zostaje. Przed aktualizacją zrób kopię
  (Ustawienia → Kopie).

## [0.6.0-rc.1] — 2026-12-19 — pre-release

### Dodano
- **Ciśnienie ze sterownika (ADR-055, firmware od 0.6.0-rc.3):** bieżąca wartość na pulpicie i zakładka „Czujniki” przy
  sterowniku: wykres z 1 h, 24 h, 7 dni, 30 dni lub roku z zaznaczonym podlewaniem oraz średnia, najniższa i najwyższa
  wartość według sekcji. Odczyt co 5 s przez REST, zapis co minutę, 400 dni. Brak odczytu to przerwa na wykresie.

### Uwaga przy aktualizacji
- Baza przechodzi na schemat 3 i nie otworzy się w starszym serwerze. Przed aktualizacją zrób kopię (Ustawienia → Kopie).

## [0.5.0] — 2026-12-19

Pierwsze wydanie serwera z własną wersją (ADR-038). Kod taki sam jak w 0.5.0-rc.2; zmienił się tylko numer wersji.
Reguły dni, okres w roku i korekty wymagają firmware od 0.5.0-rc.6, aktualizacja sterownika z serwera firmware od 0.4.0.

### Najważniejsze zmiany od 0.4.3
Szczegóły w sekcjach 0.5.0-rc.1 i 0.5.0-rc.2 niżej.
- Mapa ogrodu z informacjami o sekcjach, celowo bez sterowania.
- Czytelny widok sterownika: konfiguracja, dane sekcji i polecenia.
- Lista wydań firmware z GitHub i usuwanie pobranych obrazów.
- Reguły dni, okres w roku i korekty w edytorze, podglądzie i kalendarzu.

## [0.5.0-rc.2] — 2026-12-17 — pre-release

### Zmieniono
- **Mapa ogrodu pokazuje informacje o sekcjach** (prośba właściciela; celowo bez sterowania). Sekcję wybiera się na
  planie albo na liście obok: stan i pozostały czas, ostatnie podlewanie i suma z tego dnia, następne podlewanie
  (program i czas po korekcie), ostatnie 7 dni. Przy podanym wydatku i powierzchni także litry i l/m².
  Drugi widok koloruje plan według tego, jak dawno sekcja była podlewana.
- Sekcja sterownika bez łączności jest opisana „brak łączności”, a nieznany stan wyjścia „stan wyjścia nieznany”:
  mapa nie pokazuje wtedy ostatniego stanu jako aktualnego.
- Rysowanie obszarów: osobny tryb „Edytuj plan”, widoczne rogi, cofanie punktu, oznaczenie sekcji już narysowanych.
  Etykiety nie są zniekształcone na planach innych niż kwadratowe i mieszczą się w sekcjach o kształcie litery L.
- `GET /api/map` podaje dla sekcji także `enabled`, `flow_lpm`, `area_m2`, `history` i `next`.

### Poprawiono
- Sterownik połączony tylko przez REST nie miał na serwerze listy programów ani ich terminów (został tylko najbliższy
  start). Teraz są takie same jak przez MQTT.

## [0.5.0-rc.1] — 2026-12-17 — pre-release

### Dodano
- **Faza „Wsiąkanie (Cycle & Soak)”** sterownika (`phase` = `soak`, firmware z ADR-042) w pulpicie i widoku
  sterownika; schemat `state` protokołu zna nową wartość. W tej fazie sterownik nic nie podlewa (stan jak bezczynny
  dla wykrywania nieaktualnego MQTT), a ponowienie konfiguracji czeka do `idle` jak dotąd.
- **Lista wydań firmware** w Ustawienia → Firmware zamiast wpisywania tagu (ADR-039): wydania firmware z repozytorium
  `GC_RELEASES_REPO` od 0.4.0 z obrazem sterownika, najnowsze na górze, z oznaczeniem stabilne/pre-release, datą
  i „pobrane”; przycisk odświeżania. Serwer pyta API GitHub najwyżej co 10 minut (odświeżenie: co 30 s), tylko dla
  administratora. Bez dostępu do GitHub tag można wpisać ręcznie jak dotąd. Nowy endpoint `GET /api/firmware/releases`.
- **Reguły dni, okres w roku i korekty programów** (firmware od 0.5.0-rc.6, ADR-047/048): edytor konfiguracji i podgląd
  sterownika pokazują dni podlewania (dni tygodnia, co N dni, parzyste, nieparzyste), okres w roku, korektę miesięczną
  i korektę sekcji; kalendarz liczy z nich terminy i czasy. Dla starszego firmware pola są ukryte.
- **Usuwanie pobranych obrazów firmware** (prośba właściciela): przycisk kosza w tabeli obrazów w Ustawienia →
  Firmware (administrator, z potwierdzeniem). Usuwa plik i wpis z serwera, zapis `firmware_deleted` w dzienniku zmian;
  w trakcie wysyłania tego obrazu do sterownika odmowa `409 image_in_use`. Endpoint `DELETE /api/firmware/{id}`
  istniał wcześniej bez przycisku. Zadanie wysyłki (`jobs` w `GET /api/firmware`) podaje `image_id`.

### Zmieniono
- **Widok sterownika czytelny na pierwszy rzut oka** (prośba właściciela):
  - *Konfiguracja*: kafelki (najbliższy start, włączone programy i sekcje, korekta w tym miesiącu), programy osobno
    z godzinami, dniami, łącznym czasem i listą kroków, sekcje w tabeli z cyklem i wsiąkaniem, korekta miesięczna jako
    paski. Gdy sterownik nie jest w trybie automatycznym, kafelek mówi, że harmonogram nie działa. Edytor ma części
    Programy, Sekcje i Korekty i zastępuje podgląd na czas zmian; projekt zmian jest osobną kartą u góry.
  - *Dane sekcji*: jedna tabela i jeden przycisk zapisu dla wszystkich zmienionych sekcji, informacja, ile sekcji ma
    podany wydatek. Nieustawiony kolor nie jest już zapisywany jako domyślny.
  - *Polecenia*: zdania z nazwą sekcji lub programu i czasem zamiast nazw technicznych, wynik i powód odmowy słowami,
    podział na dni. Powiadomienia o poleceniach używają tych samych opisów.

### Poprawiono
- Czas zaplanowanego przebiegu w kalendarzu nie liczył przerw między cyklami Cycle & Soak (ADR-042).
- Błąd HTTP sterownika przy dodawaniu (np. `/info` zwraca 503) albo GitHub przy imporcie obrazu kończył się błędem
  500 zamiast komunikatu `device_info_failed` / `release_download_failed` (kolizja pola `status` z parametrem
  `ApiError`).

### Zmieniono
- **Domyślny wybór firmware: najnowsze wydanie stabilne** (prośba właściciela): w Ustawienia → Firmware zarówno lista
  wydań do pobrania, jak i obraz do wysłania do sterownika domyślnie wskazują najnowsze wydanie stabilne (po Promote),
  a nie najnowsze w ogóle; pre-release trzeba wybrać świadomie. Obrazy do wysłania są ułożone od najnowszej wersji
  z oznaczeniem stabilne/pre-release. Na telefonie tabela obrazów pokazuje wersję, stan i przycisk usuwania.
- **Własna wersja serwera:** `server/VERSION` (początkowo 0.5.0-dev) zamiast wspólnego `VERSION` firmware. Obraz, `/api/health`
  i zakładka System pokazują wersję serwera. Wydanie serwera nie wymaga już nowego obrazu firmware ani raportu HIL.
- **Wydania serwera:** tag `server-vX.Y.Z` → testy serwera, obraz z testem dymnym i skanem,
  `ghcr.io/<owner>/gardencontrol-server:<wersja>` z atestacją, paczka `gardencontrol-server-<wersja>.tar.gz`
  i wydanie GitHub „GardenControl Server X” (nigdy *Latest*).
