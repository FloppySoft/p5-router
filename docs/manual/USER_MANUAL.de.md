🇬🇧 [English](USER_MANUAL.md) · 🇩🇪 [Deutsch](USER_MANUAL.de.md) · 🇪🇸 [Español](USER_MANUAL.es.md) · 🇫🇷 [Français](USER_MANUAL.fr.md) · 🇨🇳 [中文](USER_MANUAL.zh-CN.md) · 🇯🇵 [日本語](USER_MANUAL.ja.md) · 🇧🇷 [Português](USER_MANUAL.pt-BR.md)

# airtrap — Benutzerhandbuch

airtrap ist ein taschengroßer **Airgap-first-WLAN-Filterrouter** für Fernseher, Spielkonsolen und IoT-Geräte. Er startet immer offline und geht nur ins Internet, wenn du es ausdrücklich erlaubst.

---

## 1. Unterstützte Hardware

- **ESP32-C3 SuperMini OLED** (`0.42"` `72×40` SSD1306) — Hauptziel; funktioniert auch ohne angeschlossenes Display.
- **ESP32-C6** & **ESP32-S3** — headless (4 MB+ Flash; noch nicht auf echter Hardware getestet).
- **Nicht unterstützt:** klassischer ESP32, ESP32-S2, ESP32-C2, ESP32-H2.

---

## 2. Firmware flashen

### Option A — Web Flasher (empfohlen, keine Installation nötig)

1. Öffne **[https://floppysoft.github.io/airtrap/](https://floppysoft.github.io/airtrap/)** in Chrome, Edge oder Brave.
2. Verbinde dein Board mit einem **Daten-USB-Kabel** (reine Ladekabel funktionieren nicht).
3. Klicke auf **Connect & Install** und wähle den seriellen Port.
   - **Neues Board:** **Erase device** aktivieren.
   - **Update:** **Erase device** deaktiviert lassen, um gespeicherte Einstellungen zu behalten.
4. Der Web Flasher erkennt automatisch **ESP32-C3**, **ESP32-C6** oder **ESP32-S3** und installiert die passende Firmware.
5. **Keine Verbindung?** **BOOT** gedrückt halten, **RST** kurz drücken, **BOOT** loslassen und erneut versuchen.

### Option B — Manuelles Flashen

Lade `airtrap-v*-<chip>-full.bin` aus den [GitHub Releases](https://github.com/FloppySoft/airtrap/releases) herunter und flashe die Datei an Offset `0x0` mit `esptool.py` oder einem anderen ESP-Flash-Tool.

---

## 3. Ersteinrichtung

1. Verbinde dein Smartphone oder deinen Laptop mit dem WLAN:
   - **SSID:** `airtrap`
   - **Passwort:** `airtrap!`
2. Öffne **`http://airtrap.local/`** (oder **`http://192.168.77.1/`**, falls `.local` nicht aufgelöst wird).
3. **Admin-Passwort setzen** (*Options → Admin Security*). Der Passwortschutz ist für die erste Einrichtung deaktiviert — aktiviere ihn vor dem Einsatz in geteilten Netzwerken.
4. **Heim-WLAN eintragen** (*Options → Upstream Wi-Fi*): **Scan** klicken, Router wählen, Passwort eingeben und **Save AP** klicken.
5. **Zielgerät verbinden und anheften** (TV, Konsole oder IoT-Gerät) mit dem `airtrap`-WLAN verbinden und unter **Target Config** das Profil **Target** zuweisen. Dadurch erhältst du:
   - die dynamische Adresse **`target.local`** (folgt IP-Änderungen automatisch),
   - **Training Mode** und
   - **Target Quicklinks**.

---

## 4. Internet-Kill-Switch & Steuerung

- **Jeder Start ist offline (`OFFLINE_LOCAL`).** Lokaler Datenverkehr zwischen verbundenen Geräten funktioniert weiterhin, aber nichts erreicht das Internet.
- **Internet EIN/AUS:** drücke den physischen **`BOOT`**-Taster (Umschalter beim SuperMini OLED). Beim Ausschalten wird die Internetverbindung sofort getrennt.
- **Button in der oberen Leiste:** neben dem Status-Badge kannst du das Internet auch per Web-UI umschalten, sobald der Hardware-Schalter es erlaubt.
- **Optionale Einstellungen (*Options*):**
  - *Persist internet state on reboot* — merkt sich den Internet-Status über Neustarts hinweg.
  - *Require hardware button to enable internet* — abwählen, um das Internet rein über die Web-UI einzuschalten (vorher Admin-Passwort setzen!).
  - *Button GPIO* *(nur C6/S3 headless)* — erlaubt die Neubelegung des Kill-Switch-Pins (reservierte USB-Pins werden abgelehnt; ein Pin-Wechsel schaltet sicherheitshalber das Internet AUS).

---

## 5. Firewall, Blocklisten & Training Mode

Nach einem frischen Start ist die **Policy leer**, damit nichts unerwartet blockiert wird.

### Modi (*Firewall*)

- **Blocklist** — erlaubt Internetverkehr außer übereinstimmende IPs, CIDRs und Domains. Über **Exceptions (Whitelist)** kannst du einzelne Subdomains unter einer blockierten Hauptdomain freigeben.
- **Whitelist (Default-Deny)** — blockiert alles außer explizit erlaubte Ziele.
- **Reverse-DNS raw-IP check (PTR)** *(standardmäßig aus)* — prüft direkte IP-Verbindungen per Reverse-DNS gegen die Blockliste.

### Vorgefertigte Filterlisten

1. Öffne **Firewall** und wähle eine oder mehrere Presets (Konsolen, Fernseher, Werbung/Telemetrie).
2. Klicke auf **Apply Filter Lists**.
3. Große Listen werden im Browser in den 512 KiB großen Policy-v2-Slot kompiliert (~18.000–20.000 typische Domains).

### Training Mode

1. Gehe online und stelle sicher, dass ein Zielgerät **angeheftet** ist.
2. Aktiviere **Training Mode** unter **Firewall**.
3. Jede nicht zugeordnete DNS-Anfrage des Zielgeräts wird **blockiert** und unter **Traffic** gelistet.
4. Klicke einzelne Domains unter **Traffic** an, um sie zu erlauben oder zu blockieren, und schalte Training Mode danach wieder aus.

### Backup & Wiederherstellung

Exportiere und importiere deine Regeln direkt in **Firewall** als **JSON**, **Klartext (TXT)** oder über die **Zwischenablage**. Für sehr große Policies steht der Binär-Export bereit.

---

## 6. Quicklinks & Target Config

- **Target Config** dient zum Anheften verbundener Geräte (`target` / `phone` / `dev`) und zum Anpassen des Ziel-Hostnamens (Standard: `target.local`).
- **Quicklinks** speichert bis zu 16 lokale HTTP/HTTPS-Verknüpfungen (Web-UI, SSH usw.), die automatisch der IP des angehefteten Zielgeräts folgen und die Erreichbarkeit jedes Ports prüfen.

---

## 7. Display-Optionen (OLED)

Auf Boards mit OLED unter *Options → Display (OLED)*:

- **Screensaver (rotating AT logo)** — zeigt im Leerlauf das animierte `AT`-Logo.
- **Traffic only (hide stats lines)** — nutzt alle 5 Zeilen für das Live-Traffic-Log (weiß auf schwarz).
- **Show allowed traffic (`A:` prefix)** — zeigt zusätzlich erlaubte DNS-Anfragen an.

Wird beim Start kein OLED erkannt, läuft airtrap automatisch headless und deaktiviert diese Optionen.

---

## 8. Fehlerbehebung & Reset

- **Admin-Passwort vergessen / ausgesperrt:** **`BOOT`-Taste lange gedrückt halten**, um einen Factory Reset auszulösen (löscht gespeicherte Einstellungen und Passwort).
- **Display zeigt `FAULT` / schnelles LED-Blinken:** Status unter **Router Status** prüfen — meist überlappt das Heim-WLAN mit `192.168.77.0/24` oder es liegt ein Policy-Fehler vor.
- **Kein Internet nach Tastendruck:** SSID/Passwort unter *Options → Upstream Wi-Fi* prüfen und kontrollieren, ob **Router Status** `ONLINE_FILTERED` anzeigt.
- **Web Flasher verbindet nicht:** anderes USB-*Daten*-Kabel testen, serielle Monitore schließen oder **BOOT** halten, **RST** drücken, **BOOT** loslassen und erneut **Connect & Install** klicken.
- **Nach Firmware-Updates:** größere Konfigurationsänderungen können gespeicherte Einstellungen einmalig zurücksetzen — exportiere deine Filterlisten vor größeren Updates.

---

## Weiterführende Doku

- [README.de.md](../../README.de.md) — Projektübersicht
- [architecture.md](../../architecture.md) — System- & Firewall-Architektur (Englisch)
- [features.md](../../features.md) — Technische Features & Sicherheitshinweise (Englisch)
- [DEV_MANUAL.md](DEV_MANUAL.md) — Entwicklerbefehle & Build-Anleitung (Englisch)
