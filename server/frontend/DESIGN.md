# GardenControl Server — system wizualny panelu

Krótki opis zasad wyglądu i zachowania panelu serwera (`server/frontend`). Dotyczy tylko panelu serwera. Panel wbudowany w sterownik (`web/`) ma ten sam wygląd, ale własny, mały kod bez zależności (ADR-049): po zmianie kolorów w `src/index.css` przelicz je też w `web/app.css`.

## Kierunek

Styl monitoringu na żywo: spokojne, jasne tło, karty z dużą ilością powietrza i kolor użyty **tylko po to, żeby coś znaczył**. Panel ma być czytelny w ogrodzie na telefonie i wygodny na komputerze. Tryb ciemny jest pełnoprawny i ma własne wartości kolorów, a nie automatyczne odwrócenie jasnego.

## Kolory (tokeny w `src/index.css`)

Komponenty używają wyłącznie tokenów semantycznych (`bg-primary`, `text-water`, `border-destructive/30`…), nigdy surowych wartości hex.

| Token | Znaczenie | Przykłady |
|---|---|---|
| `primary` | marka, bezpieczne akcje, aktywna nawigacja | „Start”, „Uzbrój”, zaznaczona pozycja menu |
| `water` | **trwa podlewanie** | panel „Teraz podlewa”, wyjście „włączone”, sekcja w toku |
| `destructive` | STOP, awaria, alarm krytyczny | „STOP wszystkie”, licznik alarmów |
| `warning` | wymaga uwagi | luki w historii, rozbieżność stanu, ponowne łączenie |
| `success` | zdrowe połączenie, zakończone | „na żywo”, MQTT/REST „działa”, wykonane cykle |
| `info` | neutralne komunikaty | podpowiedzi, zaplanowane starty w kalendarzu |
| `muted` | bezczynność, dane drugorzędne | „Bezczynny”, sekcja wyłączona |

Kolor nigdy nie jest jedynym nośnikiem informacji. Każda kropka statusu (`StatusDot`) i każdy wykres mają obok tekst, a każda ikona ma etykietę.

### Wykresy

`--chart-1` (czas podlewania, zielony) i `--chart-2` (woda, niebieski) przeszły walidację palety skilla *dataviz* (`validate_palette.js`): pasmo jasności, minimalne nasycenie, separacja dla daltonistów (ΔE 16.9 deutan) i kontrast względem karty. Sprawdzono to osobno dla jasnego (#ffffff) i ciemnego (#0f1814) tła. Ciemne odcienie mają L 0.68, bo wartości 0.72 nie mieściły się w paśmie. `--chart-3` (odczyty czujników, magenta) sprawdzono w trybie `--pairs all` razem z dwoma pierwszymi: najmniejsza separacja ΔE 8.3 (jasny) i 8.4 (ciemny).

Zasady:
- jedna miara na wykres, bez drugiej osi Y (minuty i litry to dwa osobne wykresy);
- puste dni/miesiące podlewania są zerami, nie znikają; brak pomiaru czujnika to przerwa w linii, nigdy zero; dane w innej jednostce nie trafiają na tę samą linię;
- okres podlewania na wykresie czasu to zacieniowane tło w kolorze `water`;
- cienkie słupki (`barMaxWidth: 26`) z zaokrąglonym wierzchem 4 px, przerywana i stonowana siatka;
- tooltip w kolorach karty, z jednostką;
- te same dane liczbowo w tabeli pod wykresami.

## Typografia

Plus Jakarta Sans Variable, hostowana lokalnie przez `@fontsource-variable` (licencja OFL-1.1, tekst w `public/licenses/PlusJakartaSans-OFL-1.1.txt`, dołączany do obrazu). Dzięki temu działa offline i mieści się w CSP `font-src 'self'`. Liczby (czasy, liczniki, tabele) mają `tabular-nums`, żeby nie skakały przy odliczaniu.

Skala: tytuł strony `text-2xl` / `md:text-[1.75rem]` bold, tytuł karty `text-base`/`text-lg` semibold, tekst `text-sm`, opisy `text-xs text-muted-foreground`.

## Komponenty

- `components/ui/*` to prymitywy w stylu shadcn: `Button` (warianty `default`, `water`, `destructive`, `outline`, `ghost`; wysokość 40 px, `lg` 48 px), `Card` (`rounded-2xl`, `min-w-0`, żeby szerokie tabele przewijały się w karcie), `Badge` (pigułki), `Tabs` (kontrolka segmentowa, strzałki ←/→), `Dialog` (natywny `<dialog>`), `Alert`, `Input`/`Select`/`UnitInput` (jednostka w polu), `Table`.
- `components/Kit.tsx` to klocki stron: `PageHeader`, `StatCard` (`wrapSub` dla podpisu, którego nie wolno uciąć), `StatusDot` (opcjonalnie pulsująca), `IconTile`, `EmptyState`, `Progress`.
- `components/Layout.tsx` to szkielet aplikacji.
  - Desktop: boczne menu w trzech grupach (Przegląd / Dane / System), stopka z użytkownikiem i przełącznikami motywu, języka i wylogowania.
  - Telefon: dolny pasek z 4 głównymi pozycjami i „Więcej”, które otwiera arkusz z resztą stron i ustawieniami.

## Interakcja i dostępność

- Cele dotykowe mają co najmniej 40 px (przyciski, ikony w nagłówku), a pozycje dolnego paska 56 px.
- Widoczny pierścień fokusu (`focus-visible`). Przyciski z samą ikoną mają `aria-label` i `title`.
- Animacje trwają 150–300 ms i dotyczą tylko `transform`, koloru i cienia. Pulsowanie kropki „na żywo” wyłącza `prefers-reduced-motion`.
- Czas trwania podlewania podaje się w **minutach** (przelicznik na sekundy, ograniczony do `max_s` sekcji). Pasek postępu pojawia się tylko wtedy, gdy znany jest planowany czas (start z tego serwera). Panel go nie zgaduje.
- Plany i ustawienia podają czas słowami (`durationText`: „1 min 40 s”), odliczanie zegarem (`duration`: „1:40”). Edytor konfiguracji przyjmuje sekundy, bo tak zapisuje je sterownik, i pokazuje obok czas słowami.
- Widok sterownika (`pages/device/*`): najpierw odpowiedź (kafelki), potem szczegóły. Jeden wiersz lub kolumna na jedną rzecz, bez sklejania wielu wartości w plakietki. Kody poleceń i powodów zawsze słowami (`commandLabel`, `commandReason`); nieznany kod zostaje w oryginale.
- Mapa ogrodu (`pages/map/*`) tylko informuje i nie wysyła poleceń. Plan obsługuje wskaźnik, a lista obok daje to samo z klawiatury i czytnika ekranu. Stan sterownika bez łączności nigdy nie jest pokazywany jako aktualny (`liveState`).
- Bez emoji w roli ikon, tylko ikony SVG z `lucide-react`.

## Weryfikacja

- Po zmianach wyglądu: `npx tsc --noEmit`, `npx vitest run`, `npm run build` (porównaj rozmiar paczek).
- Następnie zrzuty Playwright w 1366 px i 390 px, w trybie jasnym i ciemnym.
- Na telefonie `document.documentElement.scrollWidth` musi być równe szerokości okna na każdej stronie (bez przewijania w poziomie).
- Zbudowane UI musi przejść `scripts/ci/check_ui_csp.py server/frontend/dist`, bo serwer deweloperski działa bez CSP i nie pokaże takich błędów. Vite nie wbudowuje czcionek (`assetsInlineLimit` w `vite.config.ts`).
- Ikony aplikacji powstają z `docs/images/logo.svg`.
  - Wersje „any” (`icon.svg`, `icon-192.png`, `icon-512.png`) mają zaokrąglony kafelek.
  - Wersje `icon-maskable-512.png` i `apple-touch-icon.png` (180 px) to pełny kwadrat.
  - Po zmianie ikon podbij `CACHE` w `public/sw.js`.

Serwer deweloperski z API na innym hoście:

```sh
GC_DEV_API=http://host:8088 npx vite
```

Domyślnie proxy kieruje na `127.0.0.1:8088`.
