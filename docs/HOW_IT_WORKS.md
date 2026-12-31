# Jak działa GardenControl

Przewodnik w obrazkach dla użytkownika. Wartości na rysunkach to ustawienia domyślne. Podłączenie opisuje [WIRING.md](WIRING.md).

- [Z czego się składa](#z-czego-się-składa)
- [Tryby pracy](#tryby-pracy)
- [Start według planu](#start-według-planu)
- [Przebieg programu](#przebieg-programu)
- [Cycle & Soak](#cycle--soak)
- [Korekty czasu](#korekty-czasu)
- [Co przerywa podlewanie](#co-przerywa-podlewanie)
- [Zabezpieczenia](#zabezpieczenia)
- [Dioda i brzęczyk](#dioda-i-brzęczyk)
- [Aktualizacja firmware](#aktualizacja-firmware)
- [Serwer i Home Assistant](#serwer-i-home-assistant)

## Z czego się składa
![Sterownik podlewa sam, a serwer, broker MQTT i Home Assistant są opcjonalne](images/how/system.svg)

Do podlewania wystarczy sterownik i przeglądarka. Podział zadań opisuje [HYBRID_ARCHITECTURE.md](HYBRID_ARCHITECTURE.md).

## Tryby pracy
![Z trybu rozbrojonego uzbrajasz tryb automatyczny, ręczny albo serwisowy, a STOP zawsze rozbraja](images/how/modes.svg)

Kolor kropki to kolor diody na płytce. Uzbrojenie samo niczego nie otwiera: pozwala tylko na podlewanie.

## Start według planu
![Pięć pytań przed startem: zegar, tryb automatyczny, deszcz, STOP, limit czasu](images/how/schedule.svg)

Program może podlewać w wybrane dni tygodnia, co kilka dni, w dni parzyste albo nieparzyste i tylko w części roku. Przyczyny pominięcia
znajdziesz w historii.

## Przebieg programu
![Zawór główny otwiera się pierwszy i zamyka ostatni, a sekcje pracują po kolei z przerwami](images/how/timeline.svg)

Sekcja włączona ręcznie w trakcie programu czeka w kolejce na swoją kolej.

## Cycle & Soak
Długie podlewanie na ciężkiej glebie albo skarpie spływa, zanim wsiąknie. Cycle & Soak dzieli je na krótsze cykle z przerwami.

![Porównanie: bez cykli 40 minut, z cyklami 60 minut, z cyklami i przeplataniem 40 minut](images/how/cycle-soak.svg)

Pola konfiguracji: [API.md](API.md#cycle--soak-od-050-adr-042).

## Korekty czasu
![Czas z programu mnożony przez korektę ogrodu, miesiąca i sekcji](images/how/adjustment.svg)

## Co przerywa podlewanie
![Tabela zdarzeń: STOP, deszcz, awaria, zanik zasilania, brak sieci, brak czasu](images/how/interruptions.svg)

## Zabezpieczenia
![Trzy warstwy w sterowniku i czwarta, wyłącznik zasilania zaworów, poza nim](images/how/safety.svg)

Pełne zasady i wyniki prób na płytce: [SAFETY.md](SAFETY.md). Miejsce wyłącznika w obwodzie: [WIRING.md](WIRING.md#2-elektrozawory).

## Dioda i brzęczyk
![Kolory i sposób migania diody oraz dźwięki brzęczyka](images/how/signals.svg)

Diodę i dźwięki sprawdzisz przyciskiem testu w panelu.

## Aktualizacja firmware
![Rozbrojenie, wysłanie pliku, kontrola, restart i próba zakończona zatwierdzeniem albo powrotem](images/how/update.svg)

Przed aktualizacją z podłączonymi zaworami odetnij ich zasilanie wyłącznikiem.

## Serwer i Home Assistant
### Dodanie sterownika
![Token z panelu sterownika, potem Wykryte, adres i token na serwerze](images/how/add-controller.svg)

### Polecenie z serwera
![Polecenie idzie przez serwer do sterownika, a wynik wraca tą samą drogą](images/how/command.svg)

### Zmiana ustawień
![Projekt zmian trafia do sterownika tylko z aktualnym numerem wersji](images/how/config-sync.svg)

### MQTT
![Sterownik publikuje stan do brokera i odbiera z niego polecenia](images/how/mqtt.svg)

Instalacja serwera: [SERVER.md](SERVER.md). Tematy i encje: [MQTT.md](MQTT.md).
