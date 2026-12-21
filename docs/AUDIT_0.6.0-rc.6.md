# Audyt GardenControl: firmware 0.6.0-rc.6, serwer 0.6.0-rc.2

Data: 2026-12-21. Audytowany kod: `b54e489`. Poprzedni pełny audyt: [AUDIT_0.3.0-dev.md](AUDIT_0.3.0-dev.md) (2026-12-11).

> **Stan 2026-12-21:** etap 1 (serwer) poprawiony w 0.6.0-rc.3: S-1…S-7, S-11, S-16, S-18 oraz części S-24 (`boot_id` z REST)
> i S-30 (STOP po nieudanej publikacji). Etap 2 (firmware i panel) poprawiony w 0.6.0-rc.6: F-1…F-10 i F-12; na płytce jeszcze nie
> sprawdzony (HIL-38). Pozostałe ustalenia są otwarte. Repozytorium jest publiczne: raport opublikować
> najwcześniej razem z poprawkami. Opisy niżej dotyczą kodu `b54e489`, sprzed poprawek.

## 1. Zakres i metoda

| Wykonawca | Zakres |
|---|---|
| Główny wątek | rdzeń firmware, warstwa płytki, panel sterownika, symulator, CI i wydania firmware, weryfikacja ustaleń serwera |
| Subagent | backend i UI serwera, Docker i Mosquitto, wydanie serwera, kontrakt ze sterownikiem |

Próby odbyły się na kopii kodu, w symulatorze i na 127.0.0.1. Nic nie było uruchamiane na płytce, na serwerze domowym ani na
produkcyjnym brokerze.

- **odtworzone** — próba pokazała błąd na obecnym kodzie;
- **kod** — wniosek z przeczytanego kodu, bez próby.

Większość prób serwera główny wątek powtórzył z tym samym wynikiem. Tylko z raportu subagenta pochodzą: S-17, S-22, S-28, S-29 a–d,
część S-9 w przeglądarce, próba S-8 w symulatorze i pomiar pamięci w S-3 (przyczynę S-3 i S-8 główny wątek potwierdził w kodzie).

**Testy przed zmianami:** `gc_tests` 269 przypadków w trzech wariantach (zwykły, ASan+UBSan, TSan), symulacje awarii i E2E MQTT
PASS, pytest 98, vitest 51, lint PASS. Nie uruchomiono E2E serwera (`server-e2e`) ani kompilacji ESP32. Żadnego z ustaleń istniejące
testy nie wykrywają.

## 2. Podsumowanie

| Priorytet | Firmware i panel | Serwer | Razem |
|---|---|---|---|
| Wysoki | 0 | 2 | 2 |
| Średni | 3 | 11 | 14 |
| Niski | 8 | 16 | 24 |
| Info | 1 | 1 | 2 |

Nie znaleziono drogi do włączenia przekaźnika z pominięciem uzbrojenia, limitów czasu albo STOP. Najważniejsze problemy dotyczą
powiadamiania o awariach, STOP wysyłanego z serwera i aktualizacji firmware.

## 3. Firmware i panel sterownika

| ID | Priorytet | Miejsce | Ustalenie i skutek | Dowód | Poprawka |
|---|---|---|---|---|---|
| F-1 | Średni | `components/gc_platform/controller_app.cpp:151-163` | Stary mechanizm zatwierdza nowy obraz po ok. 32 s bez sprawdzenia serwera WWW, NVS i konfiguracji. Kontrola z ADR-032 (60–180 s) przychodzi za późno. Obraz, który resetuje się np. w 45. sekundzie, zostaje na stałe, a ratunkiem jest tylko USB. HIL-26 zamknięto bez próby rollbacku. | kod | usunąć stary mechanizm |
| F-2 | Średni | `components/gc_platform/net.cpp:460-462` | Kontrola próbna wymaga wyłączonych wyjść. Jeśli od 60. do 180. sekundy po aktualizacji cały czas trwa podlewanie, sprawne firmware jest uznane za złe: restart w trakcie podlewania i powrót do starej wersji. | odtworzone (logika), rollback po zatwierdzeniu: kod ESP-IDF | wyjście jest zdrowe, gdy jego stan jest znany (nie `unknown`); logika w `gc_core` z testem |
| F-3 | Niski | `components/gc_core/src/controller.cpp:550` | „Rozbrój” w chwili, gdy sterownik po zaniku zasilania czeka z ponownym uzbrojeniem, zwraca `ok`, ale uzbrojenie i tak następuje. Okno trwa tyle co filtr wejść (zwykle ułamek sekundy, najwyżej 12 s). Opcja jest domyślnie wyłączona. STOP działa poprawnie. | odtworzone | rozbrojenie anuluje oczekujące przywracanie |
| F-4 | Średni | `web/app.js:785, 1046, 1059` | Ustawienie hasła MQTT lub Wi-Fi przy niezapisanych zmianach podnosi zapamiętaną rewizję. „Zapisz” nadpisuje wtedy bez ostrzeżenia zmianę zrobioną w międzyczasie z serwera (w próbie korekta 55 % wróciła do 100 %). | odtworzone | pamiętać rewizję, od której zaczęła się edycja |
| F-5 | Niski | `web/app.js:247` | Jeśli pierwsze pobranie konfiguracji się nie uda, Sekcje, Programy i Konfiguracja pokazują „Wczytywanie…” do przeładowania strony. | odtworzone | ponawiać przy odpytywaniu |
| F-6 | Niski | `web/i18n.js:185, 455` | Krytyczny alarm niezgodności wyjścia pokazuje się jako `alarm.supervisor_readback_mismatch`. Brakuje też tekstów dla `network_init_failed`, `forbidden_host`, `forbidden_origin` i `remote_requires_local_master`. | odtworzone | uzupełnić teksty, test kompletności kodów w CI |
| F-7 | Niski | `web/app.js:138` | Nazwa strefy spoza bazy IANA (pole jest dowolnym tekstem) przy włączonej korekcie miesięcznej: zakładka Programy jest pusta. | odtworzone | czas przeglądarki, gdy nazwa jest nieznana |
| F-8 | Niski | `web/app.js:433, 472` | Przyciski trybu (także „Rozbrój”) i potwierdzania alarmów powstają od nowa co 1–3 s: ginie fokus klawiatury i może zginąć kliknięcie. STOP tego nie ma. | odtworzone | przebudowa tylko po zmianie danych |
| F-9 | Niski | `web/app.js:835` | Eksport zapisuje JSON z wcięciami, ok. 2 razy większy od konfiguracji, a import odrzuca pliki ponad 24 KB. Konfiguracji powyżej ok. 12 KB (np. 16 programów i kilka czujników) nie da się odtworzyć z własnej kopii. | pomiar | sprawdzać rozmiar po usunięciu wcięć |
| F-10 | Niski | `components/gc_core/src/controller.cpp:512, 793, 916` | Zatrzymanie lub pominięcie ostatniej czekającej sekcji kończy program bez zdarzenia `program_finished`. | odtworzone (zatrzymanie) | wspólne zakończenie przebiegu |
| F-11 | Niski | `components/gc_core/src/mqtt_bridge.cpp:526` | Encje Home Assistant sekcji i programów usuniętych bez połączenia z brokerem, przed restartem, zostają na zawsze. Dla czujników to już działa. | kod | ten sam sposób co dla czujników (ADR-057) |
| F-12 | Info | `components/gc_core/src/api.cpp`, `net.cpp:466` | Drobne: `429` bez `Retry-After` wbrew `API.md`; limit żądania równy limitowi zapisu (24 KB); możliwa luka w stronie historii przy równoczesnym dopisywaniu; brak pamięci przy zapisie konfiguracji mógłby zapisać `null`; odejmowanie bez znaku w `engine_alive`. | odtworzone: `Retry-After`; reszta kod | po jednej–dwóch liniach |

## 4. Serwer

| ID | Priorytet | Miejsce | Ustalenie i skutek | Dowód | Poprawka |
|---|---|---|---|---|---|
| S-1 | **Wysoki** | `manager.py:648-662` | Numery alarmów sterownika zaczynają się od 1 po każdym jego restarcie, a serwer rozpoznaje alarm po kodzie i numerze. Ta sama usterka po restarcie nie daje powiadomienia ani webhooka i ma starą datę. | odtworzone | nowy alarm, gdy poprzedni był zakończony albo zmienił się czas zgłoszenia lub `boot_id` |
| S-2 | **Wysoki** | `manager.py:231-234, 808-819`, `Dashboard.tsx:45` | STOP nie idzie przez MQTT, gdy ostatni stan jest starszy niż próg, mimo połączonego brokera. Sterownik bez REST nie dostaje wtedy STOP wcale (`no_channel`). „STOP wszystkie” pomija sterowniki offline bez komunikatu. | odtworzone, UI: kod | STOP zawsze każdym skonfigurowanym kanałem; wynik dla każdego sterownika |
| S-3 | Średni | `app.py:31, 45` | `POST /api/firmware/import` jest zwolniony z limitu 1 MiB. Żądanie 300 MB bez logowania podnosi pamięć do 956 MB, a kontener ma limit 512 MB. Nawrót B-1. | odtworzone | zwalniać dokładne trasy, nie prefiks |
| S-4 | Średni | `manager.py:933-996` | Jeden błąd bazy (np. pełny dysk) kończy pętle odpytywania i nadzoru do restartu serwera. `/api/health` nadal zwraca `ok`. | odtworzone | obsługa wyjątków w pętli, health sprawdza zadania |
| S-5 | Średni | `manager.py:907, 986-993` | Alarm „offline” z czasu przed restartem serwera zostaje aktywny na stałe, a następna awaria nie daje powiadomienia. | odtworzone | kasować alarm przy każdym łączu online |
| S-6 | Średni | `app.py:223` | Pełny adres webhooka, zwykle z sekretem, trafia do `docker logs`. | odtworzone | poziom WARNING dla `httpx` |
| S-7 | Średni | `firmware.ts:43-47`, `Settings.tsx:421` | Dla sterownika 0.6.0-rc.5 domyślnie proponowane jest 0.5.0, bez ostrzeżenia o cofnięciu. Po cofnięciu konfiguracja z nowymi czujnikami jest odrzucana, a sterownik startuje z ustawieniami domyślnymi (ADR-057). | odtworzone (wybór) | nie proponować starszej wersji, osobne ostrzeżenie |
| S-8 | Średni | `manager.py:754-786` | Zmiana w panelu sekcji lokalnej (sieć, MQTT, RS485) blokuje zapisany projekt konfiguracji błędem `session_required`, także po uaktualnieniu bazy. | odtworzone | podstawiać aktualne sekcje lokalne |
| S-9 | Średni | `app.py:181`, `App.tsx:19`, `sw.js:25` | Karta otwarta przed aktualizacją serwera po wejściu w Statystyki staje się pusta, razem z przyciskiem STOP. Zły plik może zostać w pamięci przeglądarki. | odtworzone | 404 dla `/assets/`, ekran błędu, SW zapisuje tylko właściwe typy |
| S-10 | Średni | `server/deploy/mosquitto.acl:4` | Reguły dołączonego brokera nie obejmują encji czujników. Nie dotyczy brokera bez kont i ACL. | kod | dodać wzorzec `…_sensor` |
| S-11 | Średni | `manager.py:872-876` | Start dotarł i sterownik odpowiedział `ok`, ale zaginęło potwierdzenie brokera: serwer pisze „nieudane”. | odtworzone | uznać odebrany wynik, w razie wątpliwości `unconfirmed` |
| S-12 | Średni | `api.py:741-747` | Korekta pogodowa kasuje niezastosowany projekt zmian o innej bazie. | odtworzone | odmowa `draft_conflict` |
| S-13 | Średni | `app.py:196-199`, `backup.py:28-55` | Przy pełnym dysku puste pliki kopii wypierają dobre kopie dobowe po kilku minutach. | odtworzone | zapis do `.tmp`, rotacja liczy tylko dobre pliki |
| S-14 | Niski | `manager.py:720-743` | Równoległe zastosowanie projektu: podwójny PUT i fałszywy konflikt albo utrata świeżej zmiany. | odtworzone | blokada na sterownik |
| S-15 | Niski | `api.py:921-927` | Dwa kliknięcia uruchamiają dwa wysłania firmware, a wynik pokazuje błąd. | odtworzone | rezerwacja zadania przed `await` |
| S-16 | Niski | `manager.py:950-952` | Sterownik tylko z REST: każda aktualizacja daje fałszywy alarm offline. | odtworzone | wolne odpytywanie w czasie wysyłki |
| S-17 | Niski | `firmware.py:312-331` | Serwer nie wykrywa, że po aktualizacji wróciła stara wersja. | kod | porównać wersję po restarcie |
| S-18 | Niski | `manager.py:240, 974-990` | Jeden zgubiony odczyt REST daje alarm i webhook, choć `PROTOCOL.md` dopuszcza 15 s. | odtworzone | offline po ponad 15 s |
| S-19 | Niski | `backup.py:98-103` | Kopia „przed odtworzeniem” po nagłym zaniku zasilania może nie mieć ostatnich zapisów. | odtworzone | checkpoint WAL przed przeniesieniem |
| S-20 | Niski | `hub.py:41-50` | Zbyt wolna przeglądarka przestaje dostawać dane, ale wygląda na połączoną. | odtworzone | zwolnić miejsce i zamknąć gniazdo |
| S-21 | Niski | `manager.py:208-220` | Usunięty sterownik może wrócić na listę jako duch. | odtworzone | anulować jego zadania |
| S-22 | Niski | `sensors.py:98-138`, `api.py:535` | Wykres roczny blokuje cały serwer na ok. 1 s. | pomiar | odczyt poza pętlą zdarzeń, indeks |
| S-23 | Niski | `manager.py:351-364` | Po lokalnym STOP serwer ostrzega o rozbieżności do końca planowanego czasu. | odtworzone | kasować oczekiwanie po zdarzeniu zatrzymania |
| S-24 | Niski | `manager.py:697-701` | Po wyłączeniu MQTT każdy start serwera daje fałszywe „sterownik zrestartowany”. | odtworzone | zapisywać `boot_id` także z REST |
| S-25 | Niski | `db.py:318-321` | Nieudane rozpoczęcie transakcji zostawia zajętą blokadę: zapisy z wątków wiszą do restartu. | odtworzone | zwolnić blokadę przy błędzie |
| S-26 | Niski | `compose.yaml:16-26` | `GC_BACKUP_KEEP`, `GC_SYNC_PERIOD_S` i `GC_RELEASES_REPO` z `.env` nie działają. | kod | dodać do `environment` |
| S-27 | Niski | `manager.py:196-199` | Wymiana tokenu z pustą nazwą kasuje własną nazwę sterownika. | odtworzone | pusta nazwa = bez zmiany |
| S-28 | Niski | `Dashboard.tsx:34`, `store.ts:110` | Bez MQTT lista alarmów na pulpicie nie odświeża się sama. | kod | odświeżać po powiadomieniu |
| S-29 | Niski | `hooks.ts`, `SensorsTab.tsx`, `History.tsx`, `ConfigTab.tsx` | Nieaktualne dane: wykres poprzedniego czujnika po błędzie, „Ładowanie…” bez końca, wyścig filtrów, utrata edycji po zmianie rewizji, „Edytuj” w konflikcie zawsze kończy się błędem. | częściowo odtworzone | czyszczenie stanu, numer żądania, ukrycie „Edytuj” |
| S-30 | Info | `api.py`, `manager.py`, `app.py` | Błędy 500 przy nietypowych danych; po nieudanym STOP następny bywa „niepotwierdzony” (stare firmware); pogoda po starcie hosta dopiero po 3 h. | odtworzone, pogoda: kod | punktowo |

Ścieżki: `*.py` w `server/backend/gcserver/`, `*.ts(x)` w `server/frontend/src/`, `sw.js` w `server/frontend/public/`.

## 5. Sprawdzone bez zastrzeżeń

- **Bezpieczeństwo wyjść:** jedna sekcja naraz, przerwa przed następną, terminy z zegara monotonicznego, STOP poza kolejką, brak
  nadrabiania startów, odrzucanie wiadomości retained, DUP i przeterminowanych.
- **Uprawnienia:** token API nie zmienia wejść, zaworu głównego, limitów, sieci, MQTT ani RS485. Role w serwerze są sprawdzane na każdej
  trasie poza `health`, `setup` i logowaniem.
- **Pamięć trwała:** dwie kopie konfiguracji z CRC, dziennik historii po przerwanym zapisie, migracje bazy z cofnięciem po błędzie.
- **RS485 i czujniki:** odczyty tylko informują, brak pomiaru nigdy nie jest zerem.
- **Wydania:** akcje CI przypięte do commitów, minimalne uprawnienia, bramka HIL porównuje sumy obrazów, bez wstrzyknięć w skryptach.

## 6. Plan wdrożenia

Zasady każdego etapu: osobna gałąź i PR; najpierw test, który nie przechodzi na obecnym kodzie; `gc-verify`; CI; dopiero potem
wdrożenie. Etapy 3–6 można zamieniać kolejnością.

### Etap 1 — serwer: alarmy, STOP i szybkie zabezpieczenia
- **PR 1a:** S-1, S-2, S-4, S-5, S-11, S-16, S-18 i część S-30 o STOP.
- **PR 1b:** S-3, S-6, S-7.
- Odbiór: ten sam alarm po restarcie sterownika daje nowe powiadomienie; STOP jest wysyłany przy starym stanie MQTT; błąd bazy nie
  zatrzymuje pętli; duże żądanie bez logowania dostaje 413; w logach nie ma adresu webhooka.
- Wdrożenie: serwer 0.6.0-rc.3 na serwerze domowym, z kopią bazy i obrazem do powrotu. Bez HIL.

### Etap 2 — firmware i panel, jeden obraz
- **PR 2a (firmware):** F-1, F-2, F-3, F-10, F-12.
- **PR 2b (panel):** F-4, F-5, F-6, F-7, F-8, F-9.
- Odbiór na płytce, bez zaworów (HIL-38, wymagany od 0.6.0):
  1. aktualizacja, podlewanie uruchomione w pierwszej minucie na 5 minut → `ota_confirmed`, bez restartu;
  2. aktualizacja i odcięcie zasilania w ok. 40. sekundzie → po włączeniu wraca poprzednia wersja (dziś zostaje nowa).
- Otwarte HIL-34…37 dokończyć na tym obrazie, nie na rc.5.

### Etap 3 — serwer: kopie i projekty konfiguracji
- S-8, S-12, S-13, S-14, S-19, S-25, reszta S-30.
- Odbiór: próby pełnego dysku, równoległego zastosowania i zmiany sieci w panelu przy czekającym projekcie.

### Etap 4 — serwer: aktualizacje i stan sterownika
- S-15, S-17, S-21, S-23, S-24. S-17 po etapie 2, bo dopiero wtedy rollback w sterowniku działa zgodnie z ADR-032.

### Etap 5 — serwer: interfejs i wydajność
- S-9, S-20, S-22, S-27, S-28, S-29.
- Odbiór w przeglądarce: aktualizacja serwera przy otwartej karcie, błąd sieci w każdym widoku, telefon i komputer.

### Etap 6 — broker, wdrożenie, dokumentacja
- S-10, S-26, F-11, aktualizacja `STATUS.md`, `SERVER.md`, `MQTT.md` i tego raportu.
- S-10 wymaga próby z prawdziwym Mosquitto w izolowanym kontenerze.

### Etap 7 — wydanie stabilne 0.6.0
- Po etapach 1 i 2, zamkniętych HIL-34…38 i nocy pracy. Etapy 3–6 nie muszą go blokować.

## 7. Decyzje właściciela

Podjęte 2026-12-21:

1. Etapy 1 i 2 w tej kolejności: tak.
2. S-7, cofnięcie wersji firmware: osobne potwierdzenie, bez blokady (ADR-058).
3. Rollback na płytce jako wymagany HIL-38: tak (HIL-26 zamknięto bez tej próby).

## 8. Do czasu poprawek

- Po aktualizacji firmware nie uruchamiać podlewania, dopóki w Historii nie ma `ota_confirmed` (ok. 60 s).
- Przy wysyłaniu firmware z serwera wybrać wersję ręcznie: domyślna to 0.5.0.
- Gdy serwer pokazuje sterownik jako offline, STOP wydać w panelu sterownika albo przyciskiem.
- Nie wklejać nigdzie `docker logs` serwera, jeśli ustawiony jest webhook.
