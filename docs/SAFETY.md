# Bezpieczeństwo — wymagania nadrzędne

![Trzy warstwy w sterowniku i czwarta, wyłącznik zasilania zaworów, poza nim](images/how/safety.svg)

Rysunek jest skrótem, wiążące są zasady poniżej. Miejsce wyłącznika w obwodzie zaworów: [WIRING.md](WIRING.md#2-elektrozawory).

## Inwarianty P0 (nie podlegają obchodzeniu przez UI, MQTT ani tryb serwisowy)
- Start i reset: wszystkie wyjścia w stanie nieaktywnym, bez przywracania zapisanego ON. Najpierw ustaw bezpieczny latch ekspandera przed zmianą kierunku pinów zgodnie z dokumentacją; sprawdź stan styków podczas resetu MCU, brownout, awarii I2C i bootloadera. Jeżeli ekspander nie resetuje się wraz z MCU, sam software nie gwarantuje wyłączenia. Do potwierdzenia na stole i ewentualnego niezależnego sprzętowego odcięcia.
- **Potwierdzone na płytce (HIL-04, 2026-12-13):** przekaźnik załączony przed resetem pozostaje załączony przez cały
  postój układu w trybie pobierania (BOOT + RESET, a także wejście w bootloader wywołane przez esptool lub monitor
  przez USB). Wyłącza się dopiero po normalnym starcie firmware. Zasady:
  - instalacja z wodą wymaga niezależnego odcięcia zasilania zaworów (wyłącznik 24 VAC albo zawór główny NC
    sterowany poza ekspanderem); sam firmware tego nie gwarantuje;
  - przed wgrywaniem firmware, podłączeniem USB do komputera lub otwarciem konsoli: STOP, a potem odcięcie zasilania zaworów.
- **Potwierdzone na płytce (HIL-07, 2026-12-13):** przy awarii magistrali I2C w trakcie podlewania sterownik
  przechodzi w FAULT z alarmem `readback_failed_while_on` i stanem `output_unknown`, ale przekaźnik **pozostaje
  załączony do odzyskania magistrali** (ekspander trzyma ostatni stan i nie da się go wyłączyć programowo). Po
  powrocie I2C wyjścia są wyłączane, a wznowienie wymaga potwierdzenia alarmów. To kolejny powód niezależnego
  odcięcia zasilania zaworów.
- **Potwierdzone na płytce (HIL-28, 2026-12-17):** po płytkim spadku napięcia (`brownout`) przekaźniki, które
  pracowały przed spadkiem, włączają się na chwilę przy powrocie napięcia, zanim firmware wyłączy wyjścia — także gdy
  wznawianie jest wyłączone, bo dzieje się to przed startem programu. Zawór może dostać krótki impuls (czasu nie
  zmierzono). Firmware tego nie usunie; obejmuje to ten sam wymóg niezależnego odcięcia zasilania zaworów (ADR-050).
- Pierwsze uruchomienie, błąd konfiguracji, reset, awaria krytyczna, aktualizacja: rozbrojony. Uzbrojenie jest świadomą operacją po przejściu commissioning. Domyślna polityka: nie uzbrajaj po restarcie i nie wznawiaj przerwanego cyklu. Zmiana tej polityki tylko po odrębnej walidacji.
- **Wyjątek z wyboru właściciela (ADR-040, od 0.5.0, domyślnie wyłączony):** po zaniku lub spadku zasilania
  (`poweron`, `brownout`) sterownik może wrócić do trybu `auto`/`manual` sprzed resetu i dokończyć przerwane
  podlewanie, jeżeli od przerwania minęło nie więcej niż ustawiony limit (domyślnie 60 min, według znanego czasu).
  Nigdy po panice, watchdogu, restarcie programowym, aktualizacji, z FAULT, z trybu serwisowego, po rozbrojeniu
  (STOP), przy innej konfiguracji, przy aktywnym lub nieczytelnym wejściu STOP; najwyżej 3 wznowienia jednego
  przebiegu. Przycisk RESET na płytce ESP32-S3 zgłasza się jak zanik zasilania — do zatrzymania służy STOP.
  Walidacja na płytce: HIL-28 pass (2026-12-17).
- Maksymalnie jedna sekcja na raz (master valve wyjątek); break-before-make; brak duplikatów mapowania. Każdy start z ważnym, skończonym czasem, limit per zone i globalny limit; proponowane konserwatywne wartości początkowe 15 min domyślnie, 30 min twardy limit sekcji, 120 min limit cyklu, 2 s przerwa, wszystkie konfigurowalne w jawnych bezpiecznych granicach. Nie resetuj deadline przez powtórzone żądanie.
- Deadline oparty o czas monotoniczny; zegar RTC/SNTP tylko dla harmonogramu. Błędny czas = brak automatycznych startów. Skok czasu, DST, restart nie mogą powtórzyć cyklu ani wydłużyć otwarcia. Nie uruchamiaj przeterminowanych harmonogramów po długim przestoju.
- STOP ma najwyższy priorytet, czyści kolejkę i domyślnie rozbraja; alarm krytyczny zatrzymuje wszystkie sekcje, zamyka master, blokuje dalsze starty. Potwierdzenie alarmu nie uruchamia systemu. Testuj latencję STOP przy obciążeniu; cel software <= 250 ms dla lokalnego wyjścia w normalnych warunkach, nie obietnica bezpieczeństwa przy awarii busa. Nie oznaczaj unknown jako OFF.
- Brak MQTT/LAN/Internetu nie przerywa zdrowego lokalnego cyklu ani nie znosi deadline; nie wymaga HA. Przy reconnect nie odtwarzaj poleceń start. Przedawnione lub retained komendy odrzucaj; duplikaty nie przedłużają podlewania.
- Błąd I2C, zewnętrznego wyjścia, konfiguracji lub watchdog musi prowadzić do bezpiecznego zatrzymania albo niezależnego odcięcia. Jeżeli nie da się potwierdzić wyłączenia, pokaż stan UNKNOWN i alarm. Nigdy nie załączaj kolejnej sekcji, gdy stan poprzedniej niepewny.
- Zewnętrzny Modbus relay może pozostać ON po utracie łączności; nie włączaj do rzeczywistej instalacji bez potwierdzonego lokalnego timeoutu wyjść i/lub niezależnego, normalnie zamkniętego odcięcia wody. Testuj odpięcie A/B, restart MCU, zanik zasilania oddzielnie. Nie opieraj fail-safe wyłącznie na wysłaniu OFF po awarii magistrali.
- Wymagany czujnik nieważny/przedawniony: blokuj start lub zatrzymuj według jawnej polityki. Czujnik opcjonalny brak = funkcja ochrony niedostępna i wyświetlana jako taka. Przepływ i ciśnienie: rozruchowe okno stabilizacji, progi i histereza, kalibracja per zone. Wykrycie przepływu przy zamkniętych sekcjach to alarm, nie dowód konkretnego uszkodzenia.
- Sprzętowy STOP/odcięcie zasilania zaworów lub niezależny master valve przewidzieć w projekcie instalacji. Programowy STOP, odczyt ekspandera i watchdog nie zastępują fizycznego bezpieczeństwa, w szczególności gdy styk się sklei.

## Realizacja w firmware (od v0.2.0; na płytce sprawdzone w 0.4.0 i 0.5.0)
- **STOP a kolejka poleceń:** STOP anuluje wszystkie starty i zmiany trybu, które czekały w kolejce przed nim (`cancelled_by_stop`); polecenie, na które klient przestał czekać (timeout), nie wykona się później.
- **Wejście STOP:** aktywne **albo nieczytelne** wejście STOP zatrzymuje pracę także w trakcie podlewania i blokuje starty (`stop_input_active`).
- **Przycisk uzbrojenia (od 0.5.0, ADR-045):** wejście z funkcją `arm`, domyślnie nieprzypisane; przypisać je można
  tylko sesją hasłem. Uzbraja do trybu automatycznego dopiero po przytrzymaniu 1 s i tylko na warunkach uzbrojenia
  z panelu; nie potwierdza alarmów i nie wychodzi z FAULT. Nie uzbraja przycisk zablokowany, zwarty przy starcie, po
  błędzie odczytu wejść ani przypisany w stanie wciśniętym. Styk NC jest odrzucany (przerwany przewód = wciśnięcie).
  STOP ma pierwszeństwo i anuluje trwające przytrzymanie. Kto ma dostęp do przycisku, może włączyć harmonogram —
  umieść go tam, gdzie nie sięgną osoby postronne. Testy: `tests/test_arm_button.cpp`; na płytce HIL-32 pass
  (2026-12-17).
- **Czujnik deszczu:** nieczytelny czujnik deszczu = start z harmonogramu pomijany (`rain_unknown`); start ręczny pozostaje możliwy.
- **Deszcz w trakcie programu (od 0.6.0, ADR-053):** deszcz trwający `rain.delay_s` (domyślnie 60 s) kończy przebiegi
  z harmonogramu i tylko zamyka wyjścia, nigdy niczego nie otwiera poza ręcznie zleconą sekcją, która czekała w kolejce. To
  wygoda, nie zabezpieczenie: do zatrzymania służy STOP. Czujnik ze stykiem NC (`invert`) przy przerwanym przewodzie wygląda
  jak deszcz, więc sterownik nie podlewa. Testy: `tests/test_rain_interrupt.cpp`; na płytce HIL-35.
- **Potwierdzenie OFF:** po zapisie OFF wykonywany jest odczyt zwrotny; kanał, który nadal jest ON, przechodzi w UNKNOWN (alarm). Zapis OFF i `all_off` są ponawiane raz po błędzie I2C.
- **Reset ekspandera:** samoczynny reset ekspandera wykryty przy odczycie daje alarm `output_driver_reset`; sekcja, która powinna być włączona, przechodzi w FAULT (niezgodność odczytu).
- **UNKNOWN w Home Assistant:** encja „praca” sekcji z nieznanym stanem wyjścia ma stan `unknown`, nigdy `off`.
- **Zawór główny:** nadzór zaworu głównego bez sekcji liczy czas tylko, gdy zawór jest włączony i żadna sekcja nie pracuje.
- **Wyjścia zdalne (Modbus RTU):** w v0.2.0 tylko monitor (odczyt), zapis zablokowany w kodzie (`kOutputsLocked`), domyślnie wyłączony. Sekcja na wyjściu zdalnym wymaga włączonego zaworu głównego na wyjściu **lokalnym** (walidacja). Kolejna sekcja startuje dopiero po potwierdzeniu odczytem stanu poprzedniego polecenia zdalnego.
- **Moduły RS485 (od 0.6.0, ADR-052):** odczyt (FC03/FC04) i jeden rodzaj zapisu: adres modułu wejść analogowych na wyraźne żądanie z panelu (ADR-056), nigdy do modułu przekaźników; osobne zadanie o priorytecie niższym niż silnik. Odczyty są informacją: nie uruchamiają ani nie zatrzymują podlewania, a brak modułu lub zwarcie magistrali nie wpływa na STOP i harmonogram. Dotyczy to też czujnika ciśnienia (ADR-054): sterownik pokazuje odczyt, ale nie chroni przed brakiem wody, pęknięciem rury ani nadmiernym ciśnieniem. Na płytce do sprawdzenia w HIL-34 i HIL-36.
  Na płytce nie sprawdzono STOP w trakcie wyszukiwania modułów, tylko w symulatorze (ADR-062).
- **Czujniki 4–20 mA (od 0.6.0-rc.5, ADR-057):** pomiary, progi i przypisanie do sekcji tylko informują. Alarm `sensor_low`/`sensor_high` jest ostrzeżeniem: nie blokuje uzbrojenia, nie zmienia harmonogramu i nie zatrzymuje podlewania, a STOP działa przy każdym stanie magistrali. Brak pomiaru nigdy nie jest pokazywany jako zero ani jako bieżąca wartość. Filtr i alarmy liczy zadanie magistrali; do silnika trafia najwyżej jedno polecenie alarmu na obieg, bez czekania. Sekcję `sensors` może zmieniać token API, magistrali i listy modułów nie. Testy: `tests/test_sensors_linear.cpp`, `tests/integration/test_sensors_sim.py`; na płytce HIL-37.
- **Czas RTC:** PCF85063 uznawany za ważny tylko ze znacznikiem GardenControl, przy działającym oscylatorze i poprawnym BCD — inaczej brak harmonogramu do synchronizacji SNTP.
- **Sygnalizacja (dioda RGB, brzęczyk, od 0.3.0):** tylko informacyjna (ADR-030). Zadanie o najniższym priorytecie czyta migawkę stanu i dziennik zdarzeń, nie steruje wyjściami i nie może opóźnić STOP. Kolor diody nie jest potwierdzeniem stanu zaworów — tak jak odczyt rejestru. Cisza nocna nie wycisza potwierdzenia STOP ani przycisku uzbrojenia. Po resecie MCU dioda jest gaszona zaraz po wyłączeniu przekaźników (WS2812 pamięta ostatni kolor).
- **Wyświetlacz OLED (od 0.6.0, ADR-061):** tylko informacyjny i domyślnie wyłączony. Zadanie o najniższym priorytecie czyta migawkę stanu i nie wydaje poleceń. Ma osobną magistralę I2C, więc błąd wyświetlacza nie daje nieznanego stanu przekaźników. Wspólne zostaje zasilanie 3,3 V: zwarcie VCC w kablu może zresetować sterownik, a po resecie przekaźniki są wyłączane jako pierwsze. Obraz nie jest potwierdzeniem stanu zaworów. Na płytce odłączenie SDA nie zakłóciło podlewania (HIL-39); zwarć w kablu nie sprawdzono.
- **Przepływomierz (od 0.7.0, ADR-063):** tylko informacyjny i domyślnie wyłączony. Impulsy liczy sprzęt, a odczyt odbywa się w zadaniu serwisowym, poza silnikiem. Wynik nie uruchamia ani nie zatrzymuje podlewania i nie daje alarmów, więc **nie chroni przed wyciekiem ani suchobiegiem**. Brak impulsów nie dowodzi, że woda stoi: tak samo wygląda odłączony czujnik. Wejście przepływomierza nie może mieć funkcji STOP, deszczu ani uzbrojenia. Zmienić je można tylko sesją hasła.
- **Po zaniku zasilania (od 0.5.0, ADR-040):** opcje `power_loss.rearm`/`resume` domyślnie wyłączone i zmieniane
  tylko sesją hasłem w panelu. Uzbrojenie przechodzi te same warunki co ręczne i czeka na ustabilizowane wejścia;
  samo nic nie włącza i nie nadrabia harmonogramu. Wznowienie tylko przy znanym czasie (RTC z baterią albo SNTP)
  i w limicie od przerwania; reguła deszczu jak w harmonogramie. Testy: `tests/test_power_loss.cpp`; na płytce
  HIL-28 pass (2026-12-17, z ograniczeniem ADR-050).
- **Szybki test sekcji (od 0.5.0, ADR-041):** tylko w trybie serwisowym (świadome uzbrojenie), na czas
  ≤ `limits.service_max_s`. Jedyny przypadek bez przerwy `gap_s` między sekcjami — break-before-make zostaje: kolejna
  sekcja dopiero po zapisie OFF poprzedniej potwierdzonym odczytem rejestru, nigdy dwie sekcje naraz, limit cyklu
  i nadzór wyjść jak zawsze. Z wodą test otwiera po kolei wszystkie włączone sekcje — jak próba z wodą. Na płytce
  HIL-29 pass (2026-12-17, bez zaworów).
- **Cycle & Soak (od 0.5.0, ADR-042):** w czasie wsiąkania wszystkie wyjścia, także zawór główny, są zamknięte
  (faza `soak`); limit cyklu liczy każdy nieprzerwany okres pracy, a walidacja programu — sumę wszystkich cykli
  z przerwami, bez odliczania wsiąkania. STOP, rozbrojenie i FAULT czyszczą przebieg jak zawsze. Na płytce HIL-29 pass
  (2026-12-17, bez zaworów).
- **Liczniki eksploatacyjne (od 0.5.0, ADR-043)** są tylko informacją: nie wpływają na sterowanie i nie są
  pomiarem styków.
- Wszystkie powyższe zachowania mają testy regresji na hoście (`tests/test_audit_regressions.cpp`). Na płytce (bez obciążeń, `HARDWARE_VALIDATION.md` rozdz. 5) sprawdzone: wejście STOP (HIL-19), pomijanie harmonogramu przy deszczu (HIL-09), UNKNOWN i alarm przy awarii I2C (HIL-07), start rozbrojony z wyłączonymi wyjściami po resecie, watchdogu, panice i zaniku zasilania (HIL-05, HIL-06, HIL-20), sygnalizacja (HIL-15, HIL-24, HIL-25), a od 0.5.0 także zanik zasilania, szybki test i Cycle & Soak, liczniki, przycisk uzbrojenia (HIL-28, HIL-29, HIL-30, HIL-32). Modbus RTU poza zakresem wersji stabilnej (ADR-035), obrazy wydania bez niego.

## Serwer centralny (architektura hybrydowa, ADR-024)
- Serwer jest klientem sterownika: każde jego polecenie przechodzi przez tę samą walidację, kolejkę i `SafeOutputs`. Nie istnieje polecenie przekaźnika ani obejście trybu rozbrojenia, FAULT, UNKNOWN, limitów czasu i STOP.
- Utrata serwera, brokera lub LAN nie zmienia pracy sterownika (deadline, harmonogram, STOP lokalny). Sprawdzone w symulatorze (`test_server_sim.py`), na płytce — HIL-22.
- Brak store-and-forward: polecenie do niedostępnego sterownika jest odrzucane od razu; start bez potwierdzenia nie jest ponawiany ani wysyłany innym kanałem. Polecenia MQTT nigdy nie są retained, a sterownik odrzuca retained/DUP/przeterminowane/okno po połączeniu.
- Konfiguracja z serwera trafia do sterownika tylko z aktualnym `expected_revision`; konflikt rozstrzyga użytkownik. Dane serwera (wydatek, mapa, koszty) nie wpływają na sterowanie.
- Token API sterownika nie pozwala zmienić hasła, tokenów ani sekretu MQTT; zmiana hasła administratora unieważnia wszystkie tokeny.
- Token API (serwer) nie może zmienić wejść STOP/deszczu, zaworu głównego, limitów, sieci ani połączenia MQTT, ani zresetować konfiguracji — tylko lokalna sesja z hasłem. Inaczej serwer mógłby odmapować wciśnięty przycisk STOP i uruchomić sekcję albo przekierować MQTT i przejąć hasło brokera (audyt 0.3.0-dev, A-1/A-2).

## Security
- Domyślnie żadnej publicznej ekspozycji, brak cloud/telemetrii i uniwersalnych haseł. Provisioning z ograniczonym czasem, lokalnie i bez automatycznego podlewania. Hasła i klucze nigdy w logach, eksportach domyślnych i Git. Bezpieczne przechowywanie, ocena ryzyka HTTP w LAN; nie wystawiać poza zaufaną sieć. TLS lub zaufany reverse proxy, gdy potrzebny.
- Walidacja każdego polecenia, konfiguracji i importu; limity rozmiarów, rate limit, CSRF dla sesji przeglądarkowej, escaping HTML, brak dynamicznego eval. Broker MQTT z ACL i odrębnymi credentials; symulator własny namespace i broker. Weryfikuj świeżość i deduplikację poleceń; nie używaj wildcardów pozwalających sterować nieznanymi wyjściami.
- OTA tylko gdy rozbrojony i zawory zamknięte; weryfikacja podpisu/autentyczności i rollback przed udostępnieniem aktualizacji. Od 0.4.0 (ADR-032): warunki sprawdza silnik i zakłada blokadę konserwacji do restartu; sesja hasła albo token API z uprawnieniem `firmware`, nadanym świadomie w panelu przy tworzeniu tokenu (ADR-034, GardenControl Server wysyła tylko obrazy z wydań GitHub zgodne z SHA256SUMS); integralność (SHA-256, kontrola obrazu ESP-IDF, typ obrazu) i rollback z kontrolą zdrowia. **Podpisu nie ma** (decyzja właściciela 2026-12-13): autentyczność zapewnia wyłącznie hasło panelu i ochrona tokenu z uprawnieniem — przejęty serwer z takim tokenem może wgrać dowolny obraz z poprawnym znacznikiem. OTA nie przechodzi przez tryb pobierania, więc nie dotyczy go ograniczenie z HIL-04. Nie wypalaj eFuse ani secure boot bez osobnej decyzji użytkownika.
- Utrata SD, przepełnienie logów lub awaria UI nie blokuje STOP. Nie zapisuj konfiguracji z tajemnicami do ogólnodostępnej lokalizacji.

## Bramki
P0 host/build → READY_FOR_BENCH_TESTS tylko po rzeczywistych testach i kompilacji. HIL → dopiero po sprawdzeniu wszystkich ośmiu wyjść i zachowania w awarii. Próba z wodą → tylko po potwierdzeniu instalacji, zabezpieczeń i testu pojedynczej sekcji pod nadzorem. Nie utożsamiać stanu testowego z gotowością produkcyjną.

Stan 2026-12-19: bramka HIL zaliczona dla 0.4.0, 0.4.1 i 0.5.0 (bez obciążeń, `docs/hil-reports/`). Próba z wodą
— jeszcze nie: wymaga niezależnego odcięcia zasilania zaworów, sprawdzonej instalacji elektrycznej i testu
pojedynczej sekcji pod nadzorem.
