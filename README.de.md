🇬🇧 [English](README.md) · 🇩🇪 [Deutsch](README.de.md) · 🇪🇸 [Español](README.es.md) · 🇫🇷 [Français](README.fr.md) · 🇨🇳 [中文](README.zh-CN.md) · 🇯🇵 [日本語](README.ja.md) · 🇧🇷 [Português](README.pt-BR.md)

# airtrap Router

[![Buy me a Gemini subscription](https://img.shields.io/badge/Sponsor-Buy%20me%20a%20Gemini%20subscription-ea4aaa?logo=githubsponsors&logoColor=white)](https://github.com/sponsors/FloppySoft)

**Deine Kaffeemaschine braucht eine App? Niedlich.**

<p align="center">
  <img src="docs/assets/airtrap-oled-animated.svg" alt="Animierte airtrap-Platine: das 72×40-OLED loggt blockierte Domains im Training Mode" width="280">
  <br>
  <sub>Diesen Router gibt es für eine Handvoll Dollar.</sub>
</p>

**Airgap-first ESP32-Router** für das Internet of Shit. Hänge ihn zwischen deinen Fernseher, deine Konsole oder dein IoT-Gerät und das Internet — er zeigt dir genau, mit wem deine Geräte sprechen, und lässt dich ihm beibringen, was blockiert wird, oder vorinstallierte Blocklisten nutzen.

Wie **Pi-hole, nur ohne ein Wochenende mit Konfigurationsdateien zu opfern**. Kein Raspberry Pi, kein Docker, kein YAML. Flashen, mit dem WLAN verbinden, Admin-Seite öffnen. Fertig.

<p align="center">
  <img src="docs/assets/airtrap-hero.svg" alt="TV, Konsole und IoT-Geräte senden DNS- und IPv4-Traffic durch airtrap. Erlaubte Ziele erreichen das Internet; Werbung, Telemetrie und Tracker werden blockiert. Standardmäßig offline." width="960">
</p>

Entwickelt für das **ESP32-C3 SuperMini OLED** (`0.42"` `72×40` SSD1306) sowie für Headless-Boards mit **C3**, **C6** und **S3**. ESP32, ESP32-S2, ESP32-C2 und ESP32-H2 werden nicht unterstützt. Der Web Flasher wählt automatisch den richtigen Build.

<p align="center">
  <img src="docs/assets/supported-boards.svg" alt="Unterstützte ESP32-Varianten: ESP32-C3, ESP32-C6, ESP32-S3" width="480">
</p>

## Features

<p align="center">
  <img src="docs/assets/ui-gallery.gif" alt="airtrap mobile Web-UI: Quicklinks, Firewall training, Firewall, Exceptions" width="320">
</p>

- **Sofort einsatzbereit.** Kuratierte Blocklist-Presets für Konsolen, TVs und Werbung/Telemetrie. Ein Klick zum Aktivieren.
- **Browser-Installation.** Direkt aus Chrome/Edge mit dem Web Flasher installieren — ohne Toolchain.
- **Airgap first.** Startet offline; Internet fließt erst, wenn du den physischen Kill-Switch umschaltest. Fail-closed Firewall.
- **Training Mode.** Sieh jede DNS-Anfrage live auf dem OLED und in der Web-UI; erlaube oder blockiere direkt.
- **`target.local` + Quicklinks.** Dynamischer Alias, der der IP des Zielgeräts folgt, plus Service-Links mit Erreichbarkeitstest.
- **Fork-freundlich.** Profil-Pakete passen Branding, Presets und Endpunkte an, ohne den Kern anzufassen.

## Nachteile

- **Begrenzte Geschwindigkeit.** WLAN-NAPT auf einem ESP32-C3 reicht für Filterung und Updates, nicht für Downloads mit voller Bandbreite oder latenzkritisches Gaming.
- **Begrenzter Speicher.** 4 MB Flash mit einem 512 KiB Policy-v2-Slot (~18k–20k typische Domains über den Browser-Compiler; die Legacy-JSON-API ist auf 1.024 Domains pro Liste begrenzt). Das Traffic-Log ist ein kleiner RAM-Ringpuffer.
- **Kein Heimrouter.** Gedacht zum Isolieren und Prüfen weniger Geräte, nicht als Ersatz für Router, netzwerkweites Pi-hole oder VPN. Nur IPv4.

## Schnellstart

1. Öffne den **[airtrap Web Flasher](https://floppysoft.github.io/airtrap/)** in Chrome/Edge/Brave.
2. Verbinde dein Board (mit einem *Daten*-USB-Kabel) und klicke **Connect & Install**.
   - Neues Board: **Erase device** aktivieren. Update: deaktiviert lassen, um Einstellungen zu behalten.
   - Keine Verbindung? **BOOT** halten, **RST** tippen, **BOOT** loslassen, nochmal versuchen.
3. Kein Chrome? Lade `airtrap-v*-full.bin` aus den [Releases](https://github.com/FloppySoft/airtrap/releases).

Danach:

1. Verbinde dich mit WLAN **`airtrap`** (Passwort `airtrap!`) und öffne **`http://airtrap.local/`**.
2. **Admin-Passwort setzen** (*Options → Admin Security*) — es ist standardmäßig offen, was nur in vertrauenswürdigen Netzen charmant ist.
3. **Heim-WLAN hinzufügen** unter *Options → Upstream Wi-Fi* (Scan → wählen → Passwort → **Save AP**).
4. Verbinde TV, Konsole oder Kaffeemaschine mit `airtrap` und hefte das Gerät unter **Target Config** an — für `target.local`, Training Mode und Quicklinks.

## Handbücher

- **[Benutzerhandbuch](docs/manual/USER_MANUAL.de.md)** — Flashen, Einrichtung, Kill-Switch, Blocklisten, Training Mode, Backups, Display-Optionen und Fehlerbehebung.
- **[Entwicklerhandbuch](docs/manual/DEV_MANUAL.md)** — alle Befehle, Multi-Board-Builds, Flashen, Tests, Linting, Forks und CI/Releases (Englisch).
- **[Architektur](architecture.md)** — Komponenten, Tasks, Firewall- & DNS-Pipelines, A/B-Policy-Speicher und Zustandsmaschine (Englisch).
- **[Features & Technischer Leitfaden](features.md)** — technische Übersicht, Sicherheitshinweise, Blocklist-Quellen und Profil-Pakete (Englisch).

## Entwicklungsmethodik

Dieses Projekt ist **SDD-zertifiziert** ([Slop-Driven Development](https://gist.github.com/FloppySoft/5bce870eef126542f4a89f54bb06eaa1)). Der Zyklus ist *red, red, green, green, reslop*.

Wie TDD, nur dass das Zertifikat selbst ausgestellt ist und die Tests die Fehler der KI fangen, nicht deine. Keine Sorge: **148 Host-Tests grün, cppcheck sauber** — das ist gründlich verifizierter Slop.

## Lizenz

[MITNC-1.1](LICENSE) (`LicenseRef-MITNC-1.1`, source-available). Community-Blocklisten behalten ihre eigenen Lizenzen — siehe [features.md](features.md#community-blocklists--licensing).
