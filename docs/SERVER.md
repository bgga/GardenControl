# GardenControl Server — instalacja i obsługa

Centralna aplikacja do zarządzania wieloma sterownikami GardenControl: pulpit, sterowanie, konfiguracja,
historia, statystyki zużycia wody i kosztów, kalendarz, mapa ogrodu, alarmy, użytkownicy. Działa w Dockerze, jako PWA
na telefonie, po polsku i angielsku.

Serwer jest **opcjonalny**: sterowniki pracują bez niego, a on nie omija ich zabezpieczeń
([HYBRID_ARCHITECTURE.md](HYBRID_ARCHITECTURE.md), ADR-024). Serwer ma własną wersję i wydania (`server/VERSION`, tagi
`server-vX.Y.Z`, obraz `ghcr.io/bgga/gardencontrol-server:<wersja>`, ADR-038); do 0.4.3 wydawany razem z firmware.
Zgodność ze sterownikami wynika z protokołu (`proto`, `caps`), nie z numeru wersji. Status sprzętu sterownika wynika z jego raportu HIL — serwer go
nie zmienia, tylko pokazuje.

![Widok sterownika w serwerze (symulator)](images/server-device.png)

## 1. Wymagania

- Docker Engine z Compose v2.24+ (składnia `!reset` w nakładce Traefik) **albo** Python 3.13 + Node 24 (uruchomienie bez Dockera, `scripts/run-server.sh`).
- Sterowniki z firmware ≥ 0.3.0 (`proto` 1) dla pełnej funkcjonalności; 0.2.0 tylko w trybie ograniczonym (MQTT).
- Broker MQTT (istniejący lub z profilu `mqtt`) — opcjonalny; bez brokera serwer działa przez REST (odpytywanie co 5 s).

## 2. Uruchomienie w Dockerze

```bash
cp .env.example .env                        # ustaw GC_MQTT_HOST, GC_MQTT_USERNAME, plik hasła
install -d -m 700 secrets && install -m 644 /dev/null secrets/mqtt_password && $EDITOR secrets/mqtt_password   # opcjonalnie
docker compose up -d --build                # http://127.0.0.1:8088/
docker compose logs server | grep "SETUP CODE"   # kod do utworzenia konta administratora (ważny 30 min)
```

Domyślnie port HTTP jest dostępny tylko na `127.0.0.1`. Dostęp zdalny: przez Traefik (rozdz. 4) albo świadomie `GC_HTTP_BIND=<adres LAN>` (bez TLS — tylko zaufana sieć).

Kontener: użytkownik bez uprawnień (uid 10001), system plików tylko do odczytu, `cap_drop: ALL`, `no-new-privileges`, dane w wolumenie `gcdata` (`/data`: baza SQLite, kopie, obrazy firmware). Hasło MQTT jako Docker secret (`GC_MQTT_PASSWORD_FILE`). Compose bez Swarm montuje plik z właścicielem i uprawnieniami z hosta, a serwer działa jako uid 10001 — dlatego plik ma 644, a przed innymi użytkownikami hosta chroni go katalog `secrets/` z uprawnieniami 700 (alternatywa: `sudo chown 10001` i 600). Plik nieczytelny kończy start serwera czytelnym komunikatem. Katalog `secrets/` jest ignorowany przez Git.

### Zmienne środowiskowe

| Zmienna | Domyślnie | Opis |
|---|---|---|
| `GC_MQTT_HOST`, `GC_MQTT_PORT` | puste, 1883 | broker; puste = bez MQTT |
| `GC_MQTT_USERNAME`, `GC_MQTT_PASSWORD(_FILE)` | — | konto serwera w brokerze |
| `GC_MQTT_BASE_TOPICS` | `gardencontrol` | lista po przecinku (np. `gardencontrol,gardencontrol-sim`) |
| `GC_SECURE_COOKIES` | `false` | `true` za TLS (Traefik) |
| `GC_ALLOWED_HOSTS` | puste | dozwolone nagłówki `Host` (np. publiczna nazwa za Traefikiem); adresy loopback zawsze dozwolone |
| `GC_FORWARDED_ALLOW_IPS` | `127.0.0.1` | zaufane proxy dla `X-Forwarded-*` (adresy lub podsieci CIDR); nakładka Traefik ustawia je z `GC_TRAEFIK_PROXY_IPS` — podaj podsieć sieci Traefika, bo przy `*` każdy kontener w tej sieci może podać dowolny adres klienta i obejść blokadę logowania |
| `GC_REST_POLL_S`, `GC_SYNC_PERIOD_S` | 5, 300 | odpytywanie REST bez MQTT i sterowników z czujnikami, okresowa synchronizacja |
| `GC_BACKUP_KEEP` | 7 | liczba automatycznych kopii dobowych |
| `GC_RELEASES_REPO` | `bgga/GardenControl` | repozytorium GitHub z wydaniami firmware: listę wydań serwer pobiera z API GitHub, gdy administrator otworzy Ustawienia → Firmware (najwyżej co 10 min), a obraz — tylko po kliknięciu „Pobierz i sprawdź” |
| `GC_DATA_DIR`, `GC_STATIC_DIR`, `GC_HTTP_HOST`, `GC_HTTP_PORT` | `/data`, `/app/static`, `0.0.0.0`, 8088 | w obrazie ustawione |

### Z paczki wydania (obraz z GHCR, bez budowania)
Wydania serwera (tagi `server-vX.Y.Z`, tytuł „GardenControl Server X”; wcześniej wydania łączone do `v0.4.3`) zawierają `gardencontrol-server-<wersja>.tar.gz` (compose z obrazem `ghcr.io/bgga/gardencontrol-server:<wersja>`, konfiguracja Mosquitto, nakładka Traefik, `INSTALL.md`). Obraz nie ma tagu `latest` — aktualizacja to świadoma zmiana wersji w `compose.yaml`. Pochodzenie: `gh attestation verify oci://ghcr.io/bgga/gardencontrol-server:<wersja> --repo bgga/GardenControl`. Szczegóły: `docs/CI_CD.md`.

## 3. Broker MQTT

**Istniejący broker:** utwórz konto `gcserver` i konto dla każdego sterownika (nazwa = `device_id`). ACL według `server/deploy/mosquitto.acl`: sterownik — `gardencontrol/<device_id>/#` i swoje tematy Discovery; serwer — odczyt `gardencontrol/#`, zapis wyłącznie `gardencontrol/+/cmd/#`. Serwer niczego nie zmienia w brokerze i nie publikuje wiadomości retained.

**Broker z compose (profil `mqtt`):**
```bash
docker compose --profile mqtt run --rm mqtt mosquitto_passwd -c /mosquitto/config/passwd gcserver
docker compose --profile mqtt run --rm mqtt mosquitto_passwd /mosquitto/config/passwd gc-a1b2c3
# .env: GC_MQTT_HOST=mqtt, GC_MQTT_BIND=<adres LAN hosta, aby sterowniki mogły się połączyć>
docker compose --profile mqtt up -d
```

## 4. Traefik

```bash
# .env: GC_PUBLIC_HOST=ogrod.example.lan, GC_TRAEFIK_NETWORK=<sieć Traefika>, GC_TRAEFIK_ENTRYPOINT, GC_TRAEFIK_CERTRESOLVER
docker compose -f compose.yaml -f compose.traefik.yaml up -d
```
Nakładka usuwa opublikowany port, włącza ciasteczka `Secure`, ustawia `GC_ALLOWED_HOSTS`, dodaje etykiety routera z TLS. W `compose.yaml` jest `traefik.enable=false`, więc Traefik obserwujący Dockera nie wystawi serwera przypadkiem. WebSocket (`/api/ws`) działa przez Traefik bez dodatkowej konfiguracji.

## 5. Dodanie sterownika
![Token z panelu sterownika, potem Wykryte, adres i token na serwerze](images/how/add-controller.svg)

1. W lokalnym panelu sterownika (zakładka „System” → „Tokeny API”, od firmware 0.3.0) lub przez `POST /api/v1/auth/tokens` z sesją administratora utwórz token API `gct_…` — widoczny tylko raz.
2. Sterownik z włączonym MQTT pojawi się w „Sterowniki → Wykryte”. Kliknij „Dodaj sterownik”, podaj adres REST (`http://<IP sterownika>`) i token. Serwer sprawdza, że `GET /api/v1/info` zwraca ten sam `device_id` (token jednego sterownika nie zadziała dla innego).
3. Bez MQTT: „Dodaj sterownik” z ręcznie wpisanym ID (`gc-xxxxxx`), adresem i tokenem — serwer odpytuje REST.
4. Zmiana hasła administratora sterownika unieważnia jego tokeny — trzeba je wygenerować ponownie i zaktualizować w serwerze (ponowne „Dodaj sterownik”).

## 6. Użytkownicy i role

| Rola | Uprawnienia |
|---|---|
| `viewer` | podgląd (adres webhooka zamaskowany) |
| `operator` | + polecenia (STOP, uzbrojenie, start/stop sekcji i programów, potwierdzanie alarmów, oznaczanie powiadomień jako przeczytanych — stan wspólny dla wszystkich) |
| `admin` | + konfiguracja sterowników, dodawanie/usuwanie, użytkownicy, kopie, firmware, ustawienia, dziennik zmian |

Hasła: scrypt; sesja w ciasteczku `HttpOnly; SameSite=Strict` (+ `Secure` za TLS), token CSRF w nagłówku, limit prób logowania (per adres i per istniejące konto; czas odpowiedzi nie zdradza, czy konto istnieje). Odebranie dostępu (wylogowanie, wyłączenie lub usunięcie konta, zmiana hasła, wygaśnięcie sesji) zamyka też otwarty kanał WebSocket w ciągu ok. 5 s. Treść żądań poza przesyłaniem plików: maks. 1 MiB, liczone także dla `Transfer-Encoding: chunked`. Każda zmiana i polecenie trafia do dziennika (`Ustawienia → Dziennik zmian`).

## 7. Kopie zapasowe i odtworzenie

- Automatyczna kopia dobowa w `/data/backups` (z tokenami sterowników, prawa 0600), rotacja `GC_BACKUP_KEEP`. Kopia powstaje w pliku `.part`, jest sprawdzana i dopiero wtedy dostaje swoją nazwę; rotacja liczy tylko kopie, które da się odtworzyć. Po błędzie (np. pełny dysk) następna próba jest za godzinę.
- Ręcznie: „Ustawienia → Kopie zapasowe” — domyślnie **bez sekretów** (tokeny sterowników, sesje i adres webhooka usunięte; zostają skróty haseł użytkowników — scrypt — żeby po odtworzeniu dało się zalogować); kopia z sekretami tylko jawnie.
- Odtworzenie: wgraj plik → serwer sprawdza nagłówek SQLite, `integrity_check`, wersję schematu i tabele → odtworzenie przy następnym starcie (`docker compose restart server`); poprzednia baza trafia do `backups/…-pre-restore.sqlite`.
- Konfiguracja wykonawcza i tak jest w sterownikach; utrata bazy serwera nie zatrzymuje nawadniania.

## 8. Funkcje i ograniczenia
Droga polecenia i zmiany ustawień na rysunkach: [HOW_IT_WORKS.md](HOW_IT_WORKS.md#serwer-i-home-assistant).

| Funkcja | Stan |
|---|---|
| Wiele sterowników, wykrywanie, rejestracja z weryfikacją tożsamości, dostępność (MQTT + REST) | zaimplementowane, testy |
| Polecenia z potwierdzeniem, STOP wszystkimi kanałami, brak ponowień startu | zaimplementowane, testy |
| Konfiguracja sekcji i programów (projekt → sterownik), konflikty; reguły dni, okres w roku i korekty (firmware od 0.5.0-rc.6) | zaimplementowane, testy |
| Historia, cykle, statystyki, koszty (z wydatkiem sekcji), kalendarz | zaimplementowane, testy |
| Mapa ogrodu: plan z obszarami sekcji, stan, ostatnie i następne podlewanie, ilość wody; tylko informacja, bez sterowania | zaimplementowane, testy |
| Alarmy (sterownika i serwera), powiadomienia w aplikacji + webhook | zaimplementowane, testy |
| Pogoda Open-Meteo | opcjonalne, domyślnie wyłączone; tylko propozycja korekty |
| Rejestr obrazów firmware i aktualizacja OTA | od 0.4.0 (ADR-034): lista wydań firmware z repozytorium (od serwera 0.5.0, ADR-039), pobranie obrazu z wydania GitHub i sprawdzenie z SHA256SUMS, wysłanie do sterownika ≥ 0.4.0 (rozbrojonego, token z uprawnieniem `firmware`), stan w Ustawienia → Firmware; testy; sprawdzone na płytce (HIL-26, a przy połączonym MQTT HIL-33 i aktualizacja do 0.5.0) |
| PWA, PL/EN, jasny/ciemny | zaimplementowane |
| Czujniki 4–20 mA (ciśnienie, gleba, temperatura, własna skala…): odczyt na żywo, wykres, zestawienie według sekcji, edycja | od 0.6.0 (ADR-055, ADR-057); ciśnienie z firmware od 0.6.0-rc.3, pozostałe i edycja od 0.6.0-rc.5; testy, niżej |
| Przepływomierz impulsowy | **brak** — odczyt jest w panelu sterownika i w MQTT od firmware 0.7.0 (ADR-063), serwer go jeszcze nie pokazuje i nie zapisuje |

### Czujniki (od 0.6.0, ADR-055, ADR-057)
- Pulpit pokazuje bieżące odczyty i alarmy progowe, a sterownik ma zakładkę „Czujniki”: wykres z 1 h, 24 h, 7 dni, 30 dni lub roku
  i zestawienie średniej, najniższej i najwyższej wartości osobno dla każdej sekcji i dla czasu, gdy nic nie podlewa.
  Wiersze to sekcje, które **podlewały w chwili pomiaru**; sekcje, do których czujnik jest **przypisany**, mają znacznik.
- Odczyty pochodzą z `GET status` sterownika, co `GC_REST_POLL_S` (5 s), także przy działającym MQTT. Wymagany jest adres
  REST i token. Nowo dodany czujnik pojawia się w ciągu minuty.
- Serwer zapisuje średnią, minimum i maksimum z każdej minuty, osobno dla pracującej sekcji, i trzyma je 400 dni.
  Sterownik nie przechowuje odczytów: gdy serwer nie działa albo nie ma łączności, na wykresie zostaje przerwa.
- Bez odczytu od 30 s wartość nie jest pokazywana jako aktualna („brak odczytu ze sterownika”). Przy braku pomiaru widać przyczynę
  i godzinę ostatniego sygnału.
- Zmiana rodzaju czujnika lub jednostki zaczyna nową serię danych. Starszą można wybrać nad wykresem; nigdy nie trafia na tę samą
  linię. Odczyty z końca zakresu (`quality` `limit`) są zapisywane i opisane pod wykresem.
- **Edycja:** Konfiguracja → Zmień konfigurację → Czujniki (firmware od 0.6.0-rc.5). Projekt z błędem w czujnikach jest odrzucany przy
  zapisie (`422 invalid_draft`), a sterownik i tak sprawdza wszystko ponownie. Moduły RS485 i ich adresy zmienia się w panelu sterownika.
- API: `GET /api/devices/{id}/sensors/{sensor_id}/history?t_from=&t_to=&series=` → `{step, from, to, type, unit, per_unit,
  points:[[czas, średnia, min, max]], limited:[czas], zones:[{zone_id, name, avg, min, max, minutes}], watering:[{zone_id, name, from,
  to}], series_id, series:[{id, type, unit, from, to}]}`. Wartości dzieli się przez `per_unit`: ciśnienie jest nadal w milibarach
  (1000), reszta w `unit` (1). `zone_id` 0 to czas bez podlewania, `watering` tylko dla zakresu do 8 dni, `series` wybiera starszą serię.
- Bieżący stan: pole `sensors` sterownika w `GET /api/devices`: `{id, name, state, mbar, type, unit, decimals, quality, value, current_ua,
  alarm, zones:[{id, name}], at}`; `mbar` tylko dla ciśnienia, `at` to czas ostatniego sygnału.
- Od serwera 0.6.0-rc.2 baza ma schemat 4. Zapisane ciśnienie jest przenoszone bez przeliczania, ale starszy serwer takiej bazy nie
  otworzy: przed aktualizacją zrób kopię.

### Aktualizacja firmware z serwera (od 0.4.0, ADR-034)
![Rozbrojenie, wysłanie pliku, kontrola, restart i próba zakończona zatwierdzeniem albo powrotem](images/how/update.svg)

1. W panelu sterownika (System → Tokeny API) utwórz token z zaznaczonym „Pozwól temu tokenowi aktualizować firmware”
   i podłącz nim sterownik w serwerze (Sterowniki → Dodaj sterownik; dla już dodanego sterownika dodaj go ponownie z nowym tokenem). Istniejącemu tokenowi nie da się dodać uprawnienia.
2. Ustawienia → Firmware → „Pobierz z wydania GitHub”: wybierz wydanie z listy (domyślnie najnowsze stabilne) i kliknij „Pobierz i sprawdź”. Lista
   (`GET /api/firmware/releases`, tylko administrator, ADR-039) zawiera wydania firmware z `GC_RELEASES_REPO` od 0.4.0
   z obrazem sterownika, najnowsze na górze, z oznaczeniem stabilne/pre-release i „pobrane”. Wydania serwera
   (`server-v*`) i szkice są pomijane. Serwer pyta API GitHub (`api.github.com`, bez tokenu: limit 60 zapytań na godzinę)
   najwyżej co 10 minut, a przycisk odświeżania najwyżej co 30 s. Gdy listy nie da się pobrać (brak Internetu, limit
   GitHub), tag (`vX.Y.Z` albo `vX.Y.Z-alpha|beta|rc.N`) można wpisać ręcznie. Serwer pobiera `gardencontrol-controller-<wersja>.bin` i `SHA256SUMS` z `https://github.com/<GC_RELEASES_REPO>/releases/download/<tag>/`
   i zapisuje obraz jako **zweryfikowany** tylko przy zgodnej sumie, wersji i znaczniku obrazu sterownika. Atestacji
   pochodzenia (Sigstore) serwer nie sprawdza.
3. Przy sterowniku wybierz obraz i „Wyślij do sterownika”. Domyślnie wybrany jest najnowszy obraz z wydania
   stabilnego (po Promote), a gdy sterownik ma już nowszą wersję, najnowszy nie starszy od niej (może to być pre-release). Bez listy wydań (brak dostępu do GitHub) serwer nie
   zna oznaczenia stabilne/pre-release i proponuje najnowszy obraz. Serwer sprawdza `caps` (`ota_v1`), stan (rozbrojony,
   bezczynny) i wysyła obraz z `X-Image-SHA256`. Sterownik sprawdza wszystko ponownie, restartuje się i po 60 s
   potwierdza nową wersję albo wraca do poprzedniej. Od 0.6.0-rc.4 serwer pokazuje wynik: zatwierdzona, cofnięta
   (`firmware_rolled_back`) albo bez potwierdzenia przez 15 minut (`firmware_not_confirmed`); dwa ostatnie dają też powiadomienie. Ręcznie wgranych obrazów (`.bin` z dysku) serwer nie wysyła.
   **Starsza wersja** nigdy nie jest wybrana domyślnie. Wysłanie jej wymaga drugiego potwierdzenia (API: `allow_downgrade: true`,
   bez niego 409 `downgrade_not_confirmed`, ADR-058). Przed powrotem zapisz kopię konfiguracji: starszy firmware może jej nie przyjąć.
4. Niepotrzebny obraz usuwa przycisk kosza w tabeli obrazów (`DELETE /api/firmware/{id}`, administrator, wpis
   `firmware_deleted` w dzienniku zmian). Usuwa plik i wpis z serwera; firmware wgranego w sterowniki to nie zmienia.
   W trakcie wysyłania obrazu do sterownika usunięcie jest odrzucane (`409 image_in_use`). Wydanie można potem pobrać
   ponownie.

## 9. Bez Dockera (rozwój, testy)

```bash
scripts/run-server.sh                      # .venv-server + UI z server/frontend/dist, http://127.0.0.1:18088/
GC_MQTT_HOST=127.0.0.1 GC_MQTT_PORT=18883 GC_MQTT_BASE_TOPICS=gardencontrol-sim scripts/run-server.sh   # z brokerem testowym
cd server/frontend && npm ci --ignore-scripts && npm run dev   # UI z przeładowaniem, proxy /api -> 127.0.0.1:8088
```
Testy: `docs/TESTING.md`.

## 10. Profil demonstracyjny z symulatorem

```bash
GC_MQTT_HOST=sim-mqtt GC_MQTT_USERNAME= GC_MQTT_BASE_TOPICS=gardencontrol-sim \
  docker compose --profile sim up -d --build
docker compose --profile sim logs simulator server | grep "SETUP CODE"
docker compose --profile sim down        # zatrzymanie; z -v także usunięcie danych demo
```

Uruchamia symulator (`gc-simdocker1`, panel `http://127.0.0.1:18080/`) z własnym anonimowym brokerem w wewnętrznej sieci compose (niepublikowanym na hoście). Zmienne środowiskowe przełączają serwer na ten broker — przy kolejnym `docker compose up` bez nich serwer zostałby odtworzony bez MQTT. W panelu symulatora ustaw hasło (kod z logów), w Konfiguracji MQTT: włączony, `127.0.0.1:1883`, temat bazowy `gardencontrol-sim`; w zakładce System utwórz token API. W serwerze (`http://127.0.0.1:8088/`, konto z kodu setup) sterownik pojawi się na liście wykrytych — dodaj go z adresem `http://sim-mqtt:18080` i tokenem. Profil służy wyłącznie do testów — nie łącz go z rzeczywistymi sterownikami.
