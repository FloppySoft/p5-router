🇬🇧 [English](README.md) · 🇩🇪 [Deutsch](README.de.md) · 🇪🇸 [Español](README.es.md) · 🇫🇷 [Français](README.fr.md) · 🇨🇳 [中文](README.zh-CN.md) · 🇯🇵 [日本語](README.ja.md) · 🇧🇷 [Português](README.pt-BR.md)

# airtrap Router

[![Buy me a Gemini subscription](https://img.shields.io/badge/Sponsor-Buy%20me%20a%20Gemini%20subscription-ea4aaa?logo=githubsponsors&logoColor=white)](https://github.com/sponsors/FloppySoft)

**¿Tu cafetera necesita una app? Qué tierno.**

<p align="center">
  <img src="docs/assets/airtrap-oled-animated.svg" alt="PCB animada de airtrap: la pantalla OLED 72×40 registra dominios bloqueados en Training Mode" width="280">
  <br>
  <sub>Este router puede ser tuyo por un puñado de dólares.</sub>
</p>

**Router ESP32 airgap-first** para el Internet of Shit. Colócalo entre tu televisor, consola o gadget IoT e internet, y te muestra exactamente con quién hablan tus dispositivos — luego te deja enseñarle qué bloquear o usar listas de bloqueo preinstaladas.

Piensa en **Pi-hole, pero sin sacrificar un fin de semana en archivos de configuración**. Sin Raspberry Pi, sin Docker, sin YAML. Flashea, conéctate al Wi-Fi, abre la página admin. Listo.

<p align="center">
  <img src="docs/assets/airtrap-hero.svg" alt="Tu TV, consola y gadgets IoT envían tráfico DNS e IPv4 por airtrap. Los destinos permitidos salen a internet; anuncios, telemetría y rastreadores se bloquean. Sin conexión por defecto." width="960">
</p>

Diseñado para el **ESP32-C3 SuperMini OLED** (`0.42"` `72×40` SSD1306) y placas headless **C3**, **C6** y **S3**. ESP32, ESP32-S2, ESP32-C2 y ESP32-H2 no son compatibles. El Web Flasher elige automáticamente la compilación correcta.

<p align="center">
  <img src="docs/assets/supported-boards.svg" alt="Variantes ESP32 compatibles: ESP32-C3, ESP32-C6, ESP32-S3" width="480">
</p>

## Características

<p align="center">
  <img src="docs/assets/ui-gallery.gif" alt="Interfaz móvil de airtrap: Quicklinks, Firewall training, Firewall, Exceptions" width="320">
</p>

- **Listo al instante.** Presets de listas de bloqueo para consolas, TVs y anuncios/telemetría. Un clic para activar.
- **Instalación desde el navegador.** Flashea desde Chrome/Edge con el Web Flasher — sin toolchain.
- **Airgap-first.** Arranca sin conexión; internet solo fluye cuando activas el interruptor físico. Firewall fail-closed.
- **Training Mode.** Ve cada consulta DNS en vivo en el OLED y la UI; permite o bloquea sobre la marcha.
- **`target.local` + quicklinks.** Un alias dinámico que sigue la IP del objetivo, más enlaces rápidos con verificación de puertos.
- **Fácil de bifurcar.** Los paquetes de perfil personalizan marca, presets y endpoints sin tocar el núcleo.

## Contras

- **Velocidad limitada.** Wi-Fi NAPT en un ESP32-C3 sirve para filtrar y actualizar, no para descargas a máxima velocidad ni juegos sensibles a latencia.
- **Almacenamiento limitado.** 4 MB flash con un slot Policy v2 de 512 KiB (~18k–20k dominios típicos desde el compilador del navegador; la API JSON heredada admite 1.024 dominios por lista). El log de tráfico es un pequeño búfer en RAM.
- **No es un router doméstico.** Pensado para aislar e inspeccionar pocos dispositivos, no para reemplazar tu router, Pi-hole de toda la red o VPN. Solo IPv4.

## Inicio rápido

1. Abre el **[airtrap Web Flasher](https://floppysoft.github.io/airtrap/)** en Chrome/Edge/Brave.
2. Conecta tu placa (cable USB de *datos*) y pulsa **Connect & Install**.
   - Placa nueva: marca **Erase device**. Actualización: déjalo desmarcado para conservar tus ajustes.
   - ¿No conecta? Mantén **BOOT**, pulsa **RST**, suelta **BOOT** y reintenta.
3. ¿Sin Chrome? Descarga `airtrap-v*-full.bin` desde [Releases](https://github.com/FloppySoft/airtrap/releases).

Luego:

1. Conéctate al Wi-Fi **`airtrap`** (contraseña `airtrap!`) y abre **`http://airtrap.local/`**.
2. **Establece una contraseña admin** (*Options → Admin Security*) — el panel empieza abierto por defecto, algo encantador solo en una red de confianza.
3. **Añade tu Wi-Fi doméstico** en *Options → Upstream Wi-Fi* (Scan → elegir → contraseña → **Save AP**).
4. Conecta tu TV, consola o cafetera a `airtrap` y fíjala en **Target Config** — así obtienes `target.local`, Training Mode y quicklinks.

## Manuales

- **[Manual de Usuario](docs/manual/USER_MANUAL.es.md)** — flasheo, configuración, interruptor físico, listas de bloqueo, Training Mode, copias de seguridad, opciones de pantalla y solución de problemas.
- **[Manual de Desarrollo](docs/manual/DEV_MANUAL.md)** — todos los comandos, compilación multi-placa, flasheo, pruebas, linting, forks y CI/releases (inglés).
- **[Arquitectura](architecture.md)** — componentes, tareas, pipelines de firewall y DNS, almacenamiento A/B y máquina de estados (inglés).
- **[Características y guía técnica](features.md)** — lista técnica, seguridad, fuentes de listas y paquetes de perfil (inglés).

## Metodología de desarrollo

Este proyecto está **certificado SDD** ([Slop-Driven Development](https://gist.github.com/FloppySoft/5bce870eef126542f4a89f54bb06eaa1)). El ciclo es *red, red, green, green, reslop*.

Es como TDD, solo que el certificado lo emitimos nosotros y los tests atrapan los errores de la IA, no los tuyos. Tranquilo: **148 tests en host pasando, cppcheck limpio** — es slop rigurosamente verificado.

## Licencia

[MITNC-1.1](LICENSE) (`LicenseRef-MITNC-1.1`, source-available). Las listas de la comunidad conservan sus propias licencias — consulta [features.md](features.md#community-blocklists--licensing).
