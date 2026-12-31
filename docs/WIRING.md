# Podłączenie sterownika

Instrukcja z rysunkami: od zasilania, przez zawory, po czujniki i wyświetlacz. Zacznij od rysunku całości, potem przejdź do rozdziału
o tym samym numerze.

![Cała instalacja: zasilacz, transformator z wyłącznikiem i zawory, przyciski, przepływomierz, moduł RS485, router i wyświetlacz](images/wiring/overview.svg)

> **Stan (2026-12-31):** na płytce sprawdzono zasilanie, wejścia, przekaźniki bez obciążenia, sieć, jeden moduł RS485 z czujnikiem
> ciśnienia i wyświetlacz. **Jeszcze niesprawdzone:** elektrozawory, transformator i praca z wodą. Rozdział 2 opisuje układ
> według dokumentacji, nie wykonaną instalację.

**Zanim zaczniesz:**
- **Wyłącz zasilanie sterownika, zaworów i USB** przed każdą zmianą w przewodach.
- **Część 230 V** (zasilacz, transformator, stycznik pompy) zleć elektrykowi.
- **Nową płytkę** najpierw uruchom samą, bez zaworów: [Pierwsze uruchomienie](#pierwsze-uruchomienie).

## Zaciski
![Zaciski: u góry RS485, zasilanie i wejścia, u dołu przekaźniki K8 do K1](images/wiring/terminals.svg)

Zaciski wejść są u góry, przekaźników u dołu. Kanał `CH1` na obudowie to przekaźnik K1 w panelu.

**Sprawdź styki miernikiem**, zanim podłączysz zawory. Kolejność NO, COM, NC odczytano z symboli na obudowie. Bez podlewania
przejście ma być między COM a NC, a między COM a NO ma go nie być.

## 1. Zasilanie
![Zasilacz do zacisków plus i minus, router do gniazda LAN, antena Wi-Fi](images/wiring/power-network.svg)

- Plus zasilacza do `+`, minus do `−`. Zakres to 7–36 V DC, zalecane 12 albo 24 V.
- **Jedno źródło naraz:** zasilacz albo USB, nigdy oba.
- Nigdy nie podłączaj tu transformatora 24 V AC.

## 2. Elektrozawory
![Transformator, bezpiecznik i wyłącznik zasilają zaciski COM, a zawory są między NO a wspólnym powrotem](images/wiring/valves.svg)

Założenie: zawory normalnie zamknięte (NC) na 24 V AC. Sprawdź oznaczenie na swoich.

1. Transformator 24 V AC, bezpiecznik i **wyłącznik zaworów** łączy się po kolei, a za wyłącznikiem przewód idzie do zacisków `COM`.
2. Z zacisku `NO` przewód idzie do zaworu.
3. Drugie przewody wszystkich zaworów wracają razem do transformatora.

![Schemat: transformator T1, bezpiecznik F1, wyłącznik S1, styki przekaźników i cewki zaworów](images/wiring/valves-schematic.svg)

- **Wyłącznik zaworów jest obowiązkowy.** W kilku awariach przekaźnik zostaje włączony i program nic na to nie poradzi
  ([dlaczego](HOW_IT_WORKS.md#zabezpieczenia)).
- **Zawór główny** (opcjonalny) zajmuje jeden przekaźnik, więc zostaje najwyżej 7 sekcji. Podłącza się go jak zwykły zawór i wybiera w panelu.
- **Pompa** tylko przez odpowiedni stycznik, nigdy wprost do przekaźnika.
- **Ochrona styków:** warystor albo układ RC dobrany do napięcia przemiennego. Zwykła dioda zewrze obwód.
- Transformator dobierz do prądu rozruchowego zaworów. Sekcja i zawór główny pracują jednocześnie.

## 3. Przyciski i czujnik deszczu
![Czujnik deszczu, przycisk uzbrojenia i STOP, każdy między swoim wejściem DI a DGND](images/wiring/inputs.svg)

Każde z nich to zwykły styk między wejściem `DI` a `DGND`. Potem w panelu, w Konfiguracja → Wejścia, wybierz funkcję.

| Urządzenie | Styk | Uwagi |
|---|---|---|
| STOP | NC (lepszy) albo NO | przy NC zaznacz „Styk NC (odwróć)” |
| Czujnik deszczu | NO albo NC | przy NC przerwany przewód wygląda jak deszcz, więc plan nie rusza |
| Uzbrojenie | tylko NO | działa po przytrzymaniu przez 1 s; umieść go poza zasięgiem obcych |

- `COM` przy wejściach zostaw wolny.
- Nie łącz `DGND` z minusem zasilacza sterownika: wejścia są od niego odizolowane.
- Przycisk STOP nie zastępuje wyłącznika zaworów.

## 4. Przepływomierz
Ma osobną instrukcję ze schematem, zasilaniem 5 V i kalibracją: [FLOW_METER.md](FLOW_METER.md).

## 5. RS485 i czujniki 4–20 mA
### Moduły
![Dwa moduły na jednej linii: A do A, B do B, zasilanie osobno](images/wiring/rs485.svg)

- Magistrala nie zasila modułu: potrzebuje on własnych przewodów 7–36 V DC.
- W panelu, w zakładce RS485, najpierw włącz magistralę (domyślnie jest wyłączona) i zapisz.
- Nowe moduły podłączaj **po jednym**: „Szukaj”, potem „Dodaj”. Sterownik sam nada wolny adres.
- Gdy moduł nie odpowiada, najpierw sprawdź, czy A i B nie są zamienione.

### Czujnik ciśnienia i inne czujniki dwuprzewodowe
![Plus zasilacza do czujnika, czujnik do AI1+, AI1− do minusa](images/wiring/current-loop.svg)

- Przy zasilaniu 12 V czujnik 0–16 bar zmierzy poprawnie tylko do około 12 bar. Z 24 V działa w całym zakresie.
- Czujnik trzy- albo czteroprzewodowy ma własne zasilanie. Do `AIx+` idzie wtedy jego wyjście prądowe, zgodnie z kartą katalogową.
- Obwodu zaworów 24 V AC nie wolno podłączać do modułu.

Szczegóły modułu i pomiarów: [HARDWARE.md](HARDWARE.md).

## 6. Sieć
Rysunek jest w [rozdziale 1](#1-zasilanie). Domyślnie działa kabel LAN, a adres nadaje router. Wi-Fi włącza się w panelu
(Konfiguracja → Sieć) i wymaga anteny. Obsługiwane są tylko sieci WPA2 i WPA3. Sterownik podlewa także bez sieci.

## 7. Wyświetlacz OLED
Cztery przewody do listwy pinów płytki. Podłączenie, ekrany i obudowa do druku: [OLED.md](OLED.md).

## Pierwsze uruchomienie
![Osiem kroków: sama płytka, kopia fabryczna, obraz testowy, obraz sterownika, zasilacz, ustawienia, próba na sucho, jedna sekcja z wodą](images/how/first-start.svg)

Polecenia i pliki do kroków 1–4: [FIRST_FLASH.md](FIRST_FLASH.md).

**Przed podłączeniem zaworów sprawdź:**
- [ ] Wyłącznik zaworów odcina 24 V AC (zmierzone miernikiem za wyłącznikiem).
- [ ] Bez podlewania między COM a NO nie ma przejścia na żadnym używanym kanale.
- [ ] Przycisk STOP zatrzymuje podlewanie i rozbraja sterownik.
- [ ] W panelu każda sekcja ma właściwy przekaźnik i limit czasu.
- [ ] Szybki test w trybie serwisowym klika przekaźnikami po kolei.

## Gdy coś nie działa
| Objaw | Sprawdź |
|---|---|
| Kontrolka wejścia nie reaguje na przycisk | czy drugi przewód jest w `DGND`, a nie w minusie zasilacza |
| Wejście działa odwrotnie | „Styk NC (odwróć)” w Konfiguracja → Wejścia |
| Uzbrojenie odrzucone | zwolnij STOP, potwierdź alarmy; przyczyna jest w historii |
| Przekaźnik klika, zawór nie | wyłącznik zaworów, bezpiecznik, 24 V AC między `NO` a powrotem |
| Zawór otwarty bez podlewania | **odetnij go wyłącznikiem**, potem sprawdź, czy przewód nie jest w `NC` zamiast w `NO` |
| Moduł RS485 nie odpowiada | zasilanie modułu, zamiana A i B, dwa moduły z tym samym adresem |
| Czujnik pokazuje przerwany przewód | zworkę wejścia w pozycji `ON`, plus i minus czujnika |

## Dla rozwijających projekt
Rysunki tworzy `scripts/gen_wiring_images.py`, a rysunki działania `scripts/gen_concept_images.py`. Wspólne elementy (płytka z zaciskami,
przekaźniki, przewody) są w `scripts/svgdraw.py`. Każdy nowy element sprzętu dostaje własną instrukcję, miejsce na rysunku całości
i rozdział tutaj. Zmienione rysunki obejrzyj w przeglądarce przed commitem.
