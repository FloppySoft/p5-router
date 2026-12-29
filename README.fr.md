🇬🇧 [English](README.md) · 🇩🇪 [Deutsch](README.de.md) · 🇪🇸 [Español](README.es.md) · 🇫🇷 [Français](README.fr.md) · 🇨🇳 [中文](README.zh-CN.md) · 🇯🇵 [日本語](README.ja.md) · 🇧🇷 [Português](README.pt-BR.md)

# airtrap Router

[![Buy me a Gemini subscription](https://img.shields.io/badge/Sponsor-Buy%20me%20a%20Gemini%20subscription-ea4aaa?logo=githubsponsors&logoColor=white)](https://github.com/sponsors/FloppySoft)

**Votre cafetière a besoin d'une app ? Mignon.**

<p align="center">
  <img src="docs/assets/airtrap-oled-animated.svg" alt="PCB airtrap animé : l'écran OLED 72×40 affiche les domaines bloqués en Training Mode" width="280">
  <br>
  <sub>Ce routeur peut être vôtre pour une poignée de dollars.</sub>
</p>

**Routeur ESP32 airgap d'abord** pour l'Internet of Shit. Placez-le entre votre TV, console ou objet IoT et internet : il vous montre exactement avec qui vos appareils communiquent, puis vous laisse lui apprendre quoi bloquer ou utiliser des listes de blocage préinstallées.

Pensez **Pi-hole, sans sacrifier un week-end dans des fichiers de config**. Pas de Raspberry Pi, pas de Docker, pas de YAML. Flashez, rejoignez le Wi-Fi, ouvrez l'admin. C'est tout.

<p align="center">
  <img src="docs/assets/airtrap-hero.svg" alt="TV, console et objets IoT envoient leur trafic DNS et IPv4 via airtrap. Les destinations autorisées passent ; pubs, télémétrie et traqueurs sont bloqués. Hors ligne par défaut." width="960">
</p>

Conçu pour l'**ESP32-C3 SuperMini OLED** (`0.42"` `72×40` SSD1306) et les cartes headless **C3**, **C6** et **S3**. ESP32, ESP32-S2, ESP32-C2 et ESP32-H2 ne sont pas pris en charge. Le Web Flasher choisit automatiquement le bon firmware.

<p align="center">
  <img src="docs/assets/supported-boards.svg" alt="Variantes ESP32 prises en charge : ESP32-C3, ESP32-C6, ESP32-S3" width="480">
</p>

## Fonctionnalités

<p align="center">
  <img src="docs/assets/ui-gallery.gif" alt="Interface mobile airtrap : Quicklinks, Firewall training, Firewall, Exceptions" width="320">
</p>

- **Prêt à l'emploi.** Presets de listes de blocage pour consoles, TV et pubs/télémétrie. Un clic pour activer.
- **Installation navigateur.** Flashez depuis Chrome/Edge avec le Web Flasher — aucune toolchain requise.
- **Airgap d'abord.** Démarre hors ligne ; internet ne passe que lorsque vous activez l'interrupteur physique. Pare-feu fail-closed.
- **Training Mode.** Suivez chaque requête DNS en direct sur l'OLED et l'interface web ; autorisez ou bloquez à la volée.
- **`target.local` + quicklinks.** Alias dynamique qui suit l'IP de la cible, plus des raccourcis avec sonde TCP.
- **Facile à forker.** Des profils personnalisent nom, presets et endpoints sans toucher au cœur.

## Limites

- **Débit limité.** Le NAPT Wi-Fi sur ESP32-C3 convient au filtrage et aux mises à jour, pas aux gros téléchargements ni au jeu sensible à la latence.
- **Stockage limité.** 4 Mo de flash avec un slot Policy v2 de 512 Kio (~18k–20k domaines typiques via le compilateur navigateur ; l'API JSON héritée est limitée à 1 024 domaines par liste). Le journal de trafic est un petit tampon RAM.
- **Pas un routeur domestique.** Fait pour isoler quelques appareils, pas pour remplacer votre routeur, Pi-hole réseau ou VPN. IPv4 uniquement.

## Démarrage rapide

1. Ouvrez le **[Web Flasher airtrap](https://floppysoft.github.io/airtrap/)** dans Chrome/Edge/Brave.
2. Branchez votre carte (câble USB de *données*) et cliquez **Connect & Install**.
   - Carte neuve : cochez **Erase device**. Mise à jour : laissez décoché pour garder vos réglages.
   - Pas de connexion ? Maintenez **BOOT**, appuyez sur **RST**, relâchez **BOOT**, réessayez.
3. Sans Chrome ? Téléchargez `airtrap-v*-full.bin` dans [Releases](https://github.com/FloppySoft/airtrap/releases).

Ensuite :

1. Rejoignez le Wi-Fi **`airtrap`** (mot de passe `airtrap!`) et ouvrez **`http://airtrap.local/`**.
2. **Définissez un mot de passe admin** (*Options → Admin Security*) — ouvert par défaut, charmant uniquement sur un réseau de confiance.
3. **Ajoutez votre Wi-Fi domestique** dans *Options → Upstream Wi-Fi* (Scan → choix → mot de passe → **Save AP**).
4. Connectez votre TV, console ou cafetière à `airtrap` et épinglez-la dans **Target Config** pour obtenir `target.local`, Training Mode et quicklinks.

## Manuels

- **[Manuel Utilisateur](docs/manual/USER_MANUAL.fr.md)** — flash, configuration, coupe-circuit, listes de blocage, Training Mode, sauvegardes, options d'écran et dépannage.
- **[Manuel Développeur](docs/manual/DEV_MANUAL.md)** — toutes les commandes, builds multi-cartes, flash, tests, lint, forks et CI/releases (anglais).
- **[Architecture](architecture.md)** — composants, tâches, pipelines pare-feu et DNS, stockage A/B et machine à états (anglais).
- **[Fonctionnalités & Guide technique](features.md)** — détails techniques, sécurité, sources de listes et profils (anglais).

## Méthodologie de développement

Ce projet est **certifié SDD** ([Slop-Driven Development](https://gist.github.com/FloppySoft/5bce870eef126542f4a89f54bb06eaa1)). Le cycle est *red, red, green, green, reslop*.

C'est comme le TDD, sauf que le certificat est auto-délivré et les tests attrapent les erreurs de l'IA, pas les vôtres. Rassurez-vous : **148 tests hôte réussis, cppcheck propre** — du slop rigoureusement vérifié.

## Licence

[MITNC-1.1](LICENSE) (`LicenseRef-MITNC-1.1`, source-available). Les listes communautaires gardent leurs propres licences — voir [features.md](features.md#community-blocklists--licensing).
