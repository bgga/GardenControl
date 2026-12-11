# Raporty HIL (bramka wydania stabilnego)

Wydanie GitHub jest zawsze tworzone jako **pre-release** (`UNVERIFIED_HARDWARE`). Oznaczenie wersji jako stabilnej
wykonuje wyłącznie ręczny workflow **Promote release (after HIL)** (`.github/workflows/promote-release.yml`),
po spełnieniu warunków sprawdzanych przez `scripts/ci/check_hil_report.py`:

- plik `docs/hil-reports/<wersja>.json` na gałęzi `master`,
- `result: PASS`, wypełnione `tester`, `date`, `board`,
- wszystkie testy HIL-01…HIL-20 (oraz każdy inny wymieniony, np. HIL-21…23) z wynikiem `PASS`,
- SHA-256 testowanych obrazów aplikacji identyczne z zasobami wydania (`SHA256SUMS` wydania),
- zatwierdzenie w środowisku `stable-release` (reguły ochrony ustawia właściciel repozytorium).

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
  "tests": { "HIL-01": "PASS", "HIL-02": "PASS", "...": "PASS", "HIL-20": "PASS" },
  "notes": "Odnośnik do sekcji z dowodami w docs/HARDWARE_VALIDATION.md"
}
```
