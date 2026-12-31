# Raporty HIL (bramka wydania stabilnego)

Wydanie GitHub jest zawsze tworzone jako **pre-release** (`UNVERIFIED_HARDWARE`). Oznaczenie wersji jako stabilnej
wykonuje wyłącznie ręczny workflow **Promote release (after HIL)** (`.github/workflows/promote-release.yml`),
po spełnieniu warunków sprawdzanych przez `scripts/ci/check_hil_report.py`:

- plik `docs/hil-reports/<wersja>.json` na gałęzi `master`,
- `result: PASS`, wypełnione `tester`, `date`, `board`,
- wszystkie testy wymagane dla wersji z wynikiem `PASS`: HIL-01…HIL-20, a od 0.3.0 (także `0.3.0-dev`) również
  HIL-21…HIL-25 (protokół `proto` 1, tokeny API, obciążenie serwerem, dioda stanu i brzęczyk), od 0.4.0 także HIL-26
  i HIL-27 (aktualizacja firmware, Wi-Fi i PSRAM),
  a od 0.5.0 HIL-28 (uzbrojenie i wznowienie po zaniku zasilania), HIL-29 (szybki test sekcji, Cycle & Soak), HIL-30
  (liczniki eksploatacyjne), HIL-31 (MQTT w czasie podlewania), HIL-32 (przycisk uzbrojenia, kolory trybów)
  i HIL-33 (aktualizacja przy połączonym MQTT), a od 0.6.0 HIL-34 (RS485), HIL-35 (deszcz w trakcie programu),
  HIL-36 (czujnik ciśnienia), HIL-37 (dowolny czujnik 4–20 mA, alarmy, Home Assistant), HIL-38 (próbny start nowej wersji)
  i HIL-39 (wyświetlacz OLED), a od 0.7.0 HIL-40 (przepływomierz, próba na sucho); każdy inny wymieniony
  test też musi mieć `PASS`.
- wyjątki (ADR-035): HIL-04 może mieć `ACCEPTED` (przyjęte ograniczenie sprzętu z warunkiem niezależnego odcięcia
  zasilania zaworów); od 0.4.0 HIL-13 (Modbus) nie jest wymagany, jeśli `sdkconfig` obrazów w paczce wydania nie
  włącza `CONFIG_GC_MODBUS_ENABLE`. Wpisany HIL-13 musi mieć `PASS`.
  Każdy wiersz HIL z `docs/HARDWARE_VALIDATION.md` musi być wymagany od jakiejś wersji — inaczej bramka odmawia,
- SHA-256 testowanych obrazów aplikacji identyczne z zasobami wydania: workflow pobiera wszystkie pliki wydania,
  sprawdza je względem `SHA256SUMS`, porównuje obrazy w paczce `gardencontrol-firmware-<wersja>.zip` z raportem
  i weryfikuje atestację pochodzenia z workflowu `release.yml`,
- zatwierdzenie w środowisku `stable-release` (reguły ochrony ustawia właściciel repozytorium).

Raporty w repozytorium: [`0.4.0.json`](0.4.0.json) — pierwsze wydanie stabilne (2026-12-13);
[`0.4.1.json`](0.4.1.json) — wyniki przeniesione z 0.4.0 (zmiany 0.4.1 tylko w raportowaniu statusu sprzętu),
obraz sterownika sprawdzony na płytce, commissioning zamknięty decyzją właściciela (2026-12-14); [`0.5.0-rc.7.json`](0.5.0-rc.7.json) — testy wersji próbnych
0.5.0 (HIL-28…33), tylko dla statusu sprzętu w obrazie 0.5.0, nie do Promote (ADR-051); [`0.5.0.json`](0.5.0.json) — obraz sterownika
0.5.0 sprawdzony na płytce, commissioning nieuruchomiony (2026-12-19); [`0.6.0-rc.11.json`](0.6.0-rc.11.json) — testy wersji próbnych
0.6.0 (HIL-34…39), tylko dla statusu sprzętu w obrazie 0.6.0, nie do Promote; niewykonane punkty w polu `notes` (ADR-062); [`0.6.0.json`](0.6.0.json) — obraz sterownika
0.6.0 sprawdzony na płytce, commissioning nieuruchomiony (2026-12-27). Zaliczony raport wpływa też
na status sprzętu w kolejnych buildach (`hw_status` `HIL_VALIDATED`, ADR-037, `scripts/hil_status.py`).

Opcjonalne pole `board_checked_images` mówi, które obrazy z wydania uruchomiono na płytce (`controller`,
`commissioning`). Notatki wydania stabilnego (`scripts/ci/promote_notes.py`) piszą tylko to, co z niego wynika; bez
tego pola nie twierdzą, że obrazy sprawdzono na płytce. Bramka odrzuca pustą listę i nieznane nazwy.

Szczegóły testów i dowody (zdjęcia, logi, pomiary) — `docs/HARDWARE_VALIDATION.md`. Raport nie może zawierać
haseł, tokenów ani danych sieci.

Przykład (`docs/hil-reports/0.2.0.json`):

```json
{
  "version": "0.2.0",
  "result": "PASS",
  "date": "2027-01-15",
  "tester": "Imię Nazwisko",
  "board": "Waveshare ESP32-S3-ETH-8DI-8RO (bez PoE), nr seryjny/oznaczenie",
  "controller_app_sha256": "<SHA-256 gardencontrol-controller-0.2.0.bin z wydania>",
  "commissioning_app_sha256": "<SHA-256 gardencontrol-commissioning-0.2.0.bin z wydania>",
  "board_checked_images": ["controller", "commissioning"],
  "tests": { "HIL-01": "PASS", "HIL-02": "PASS", "...": "PASS", "HIL-20": "PASS" },
  "notes": "Odnośnik do sekcji z dowodami w docs/HARDWARE_VALIDATION.md"
}
```
