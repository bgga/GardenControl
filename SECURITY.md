# Bezpieczeństwo

## Zgłaszanie podatności

Podatności zgłaszaj **prywatnie**: [Security → Report a vulnerability](https://github.com/bgga/GardenControl/security/advisories/new)
(GitHub private vulnerability reporting). Nie publikuj szczegółów w publicznym zgłoszeniu (issue), dopóki poprawka
nie jest dostępna.

W zgłoszeniu podaj:
- wersję (tag lub commit);
- komponent — firmware, panel WWW, REST/MQTT, serwer, instalator albo pipeline;
- kroki odtworzenia i spodziewany wpływ.

Szczególnie ważne są błędy, które mogą:
- włączyć lub pozostawić włączony zawór wbrew zabezpieczeniom;
- ominąć uwierzytelnianie albo uprawnienia tokenu API;
- wykonać polecenie startu z MQTT spoza okna czasowego lub ponownie (replay).

## Wspierane wersje

Projekt jest przed walidacją sprzętową. Wszystkie wydania mają status `UNVERIFIED_HARDWARE`. Poprawki trafiają
do najnowszej wersji rozwojowej. Starsze wersje nie dostają poprawek bezpieczeństwa.

## Założenia bezpieczeństwa

- **Sieć:** HTTP i MQTT działają bez TLS. Sterownik i serwer powinny pracować w zaufanej sieci lub VLAN;
  do zdalnego dostępu do serwera służy Traefik z TLS ([SERVER.md](docs/SERVER.md)).
- **Bezpieczeństwo fizyczne:** sterownik nie zastępuje zabezpieczeń hydraulicznych. Zalecany jest niezależny
  zawór główny NC lub wyłącznik zasilania zaworów ([SAFETY.md](docs/SAFETY.md)).
- **Łańcuch dostaw:**
  - zależności i akcje GitHub są przypięte, a wydania mają atestacje pochodzenia ([CI_CD.md](docs/CI_CD.md));
  - weryfikacja pliku: `gh attestation verify <plik> --repo bgga/GardenControl`.
