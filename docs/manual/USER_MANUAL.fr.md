🇬🇧 [English](USER_MANUAL.md) · 🇩🇪 [Deutsch](USER_MANUAL.de.md) · 🇪🇸 [Español](USER_MANUAL.es.md) · 🇫🇷 [Français](USER_MANUAL.fr.md) · 🇨🇳 [中文](USER_MANUAL.zh-CN.md) · 🇯🇵 [日本語](USER_MANUAL.ja.md) · 🇧🇷 [Português](USER_MANUAL.pt-BR.md)

# airtrap — Manuel Utilisateur

airtrap est un routeur Wi-Fi de poche **airgap d'abord** avec filtrage pour téléviseurs, consoles et objets IoT. Il démarre toujours hors ligne et n'accède à internet que lorsque vous l'autorisez.

---

## 1. Matériel compatible

- **ESP32-C3 SuperMini OLED** (`0.42"` `72×40` SSD1306) — cible principale ; fonctionne aussi sans écran.
- **ESP32-C6** et **ESP32-S3** — sans écran (4 Mo+ flash ; non encore testées sur matériel réel).
- **Non pris en charge :** ESP32 classique, ESP32-S2, ESP32-C2, ESP32-H2.

---

## 2. Installer le firmware

### Option A — Web Flasher (recommandé, sans installation)

1. Ouvrez **[https://floppysoft.github.io/airtrap/](https://floppysoft.github.io/airtrap/)** dans Chrome, Edge ou Brave.
2. Branchez la carte avec un câble USB de **données** (un câble de charge ne fonctionne pas).
3. Cliquez sur **Connect & Install** et choisissez le port série.
   - **Carte neuve :** cochez **Erase device**.
   - **Mise à jour :** laissez la case décochée pour conserver vos réglages.
4. Le Web Flasher détecte automatiquement **ESP32-C3**, **ESP32-C6** ou **ESP32-S3** et installe le bon firmware.
5. **Impossible de se connecter ?** Maintenez **BOOT**, appuyez sur **RST**, relâchez **BOOT**, puis réessayez.

### Option B — Flash manuel

Téléchargez `airtrap-v*-<chip>-full.bin` depuis [GitHub Releases](https://github.com/FloppySoft/airtrap/releases) et flashez-le à l'offset `0x0` avec `esptool.py` ou votre outil habituel.

---

## 3. Première configuration

1. Connectez votre téléphone ou ordinateur au réseau Wi-Fi :
   - **SSID :** `airtrap`
   - **Mot de passe :** `airtrap!`
2. Ouvrez **`http://airtrap.local/`** (ou **`http://192.168.77.1/`** si `.local` ne fonctionne pas).
3. **Définissez un mot de passe administrateur** (*Options → Admin Security*). Il est désactivé par défaut pour simplifier le démarrage — activez-le sur tout réseau partagé.
4. **Ajoutez votre Wi-Fi domestique** (*Options → Upstream Wi-Fi*) : cliquez sur **Scan**, choisissez votre routeur, saisissez le mot de passe et validez avec **Save AP**.
5. **Connectez et épinglez votre appareil cible** (TV, console, objet IoT) au Wi-Fi `airtrap`, puis assignez-lui le profil **Target** dans **Target Config**. Cela active :
   - l'alias dynamique **`target.local`** (suit les changements d'IP),
   - **Training Mode** et
   - **Target Quicklinks**.

---

## 4. Coupe-circuit internet et contrôles

- **Chaque démarrage est hors ligne (`OFFLINE_LOCAL`).** Le trafic local entre appareils fonctionne, mais rien ne sort vers internet.
- **Activer/couper internet :** appuyez sur le bouton physique **`BOOT`** (bascule sur la SuperMini OLED). Le couper bloque immédiatement tout accès internet.
- **Bouton du haut :** à côté du badge de statut, vous pouvez aussi activer/couper internet depuis l'interface web lorsque le bouton physique l'autorise.
- **Options facultatives (*Options*) :**
  - *Persist internet state on reboot* — mémorise l'état internet au redémarrage.
  - *Require hardware button to enable internet* — décochez pour activer internet uniquement depuis le web (définissez d'abord un mot de passe admin !).
  - *Button GPIO* *(cartes headless C6/S3 uniquement)* — permet de remapper la broche du bouton physique (les broches USB réservées sont refusées ; un changement coupe internet par sécurité).

---

## 5. Pare-feu, listes de blocage et Training Mode

Au premier démarrage, la **politique est vide** : rien n'est bloqué tant que vous ne choisissez pas de règles.

### Modes (*Firewall*)

- **Blocklist** — autorise internet sauf les IP, CIDR et domaines correspondants. Utilisez **Exceptions (Whitelist)** pour autoriser des sous-domaines précis d'un domaine bloqué.
- **Whitelist (Default-Deny)** — bloque tout sauf ce que vous autorisez explicitement.
- **Reverse-DNS raw-IP check (PTR)** *(désactivé par défaut)* — vérifie les connexions par IP directe via DNS inverse contre la liste de blocage.

### Listes prédéfinies

1. Ouvrez **Firewall** et sélectionnez un ou plusieurs presets (consoles, TV, pubs/télémétrie).
2. Cliquez sur **Apply Filter Lists**.
3. Les grandes listes sont compilées dans votre navigateur vers le slot binaire Policy v2 de 512 Kio (~18 000–20 000 domaines typiques).

### Training Mode

1. Passez en ligne avec un appareil cible **épinglé**.
2. Activez **Training Mode** dans **Firewall**.
3. Chaque requête DNS inconnue de la cible est **bloquée** et affichée dans **Traffic**.
4. Cliquez sur les domaines dans **Traffic** pour les autoriser ou les bloquer, puis désactivez Training Mode.

### Sauvegarde et restauration

Exportez et importez vos règles depuis **Firewall** en **JSON**, **TXT** ou via le **presse-papiers**. Utilisez l'export binaire pour les très grandes listes.

---

## 6. Quicklinks et Target Config

- **Target Config** permet d'épingler les appareils connectés (`target` / `phone` / `dev`) et de personnaliser le nom d'hôte cible (par défaut : `target.local`).
- **Quicklinks** enregistre jusqu'à 16 raccourcis HTTP/HTTPS locaux (web, SSH, etc.) qui suivent l'IP de l'appareil épinglé et testent la disponibilité de chaque port.

---

## 7. Options d'affichage (OLED)

Sur les cartes équipées d'un écran OLED, ouvrez *Options → Display (OLED)* :

- **Screensaver (rotating AT logo)** — affiche le logo animé `AT` en veille.
- **Traffic only (hide stats lines)** — consacre les 5 lignes au journal de trafic en direct (texte blanc sur fond noir).
- **Show allowed traffic (`A:` prefix)** — affiche aussi les requêtes DNS autorisées.

Si aucun écran OLED n'est détecté au démarrage, airtrap fonctionne sans écran et désactive ces options.

---

## 8. Dépannage et réinitialisation

- **Mot de passe oublié :** faites un **appui long sur le bouton `BOOT`** pour réinitialiser d'usine (efface les réglages et le mot de passe).
- **Affiche `FAULT` / LED qui clignote vite :** vérifiez **Router Status** — souvent un conflit de sous-réseau avec `192.168.77.0/24` ou une erreur de politique.
- **Pas d'internet après appui :** vérifiez le SSID/mot de passe dans *Options → Upstream Wi-Fi* et confirmez que **Router Status** affiche `ONLINE_FILTERED`.
- **Le Web Flasher ne connecte pas :** essayez un autre câble USB de *données*, fermez les moniteurs série ou maintenez **BOOT**, appuyez sur **RST**, relâchez **BOOT** puis relancez **Connect & Install**.
- **Après mise à jour :** des changements majeurs peuvent réinitialiser les réglages une fois — exportez vos listes avant une grosse mise à jour.

---

## Pour aller plus loin

- [README.fr.md](../../README.fr.md) — présentation du projet
- [architecture.md](../../architecture.md) — architecture système et pare-feu (anglais)
- [features.md](../../features.md) — détails techniques et sécurité (anglais)
- [DEV_MANUAL.md](DEV_MANUAL.md) — commandes développeur et compilation (anglais)
