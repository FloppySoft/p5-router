🇬🇧 [English](USER_MANUAL.md) · 🇩🇪 [Deutsch](USER_MANUAL.de.md) · 🇪🇸 [Español](USER_MANUAL.es.md) · 🇫🇷 [Français](USER_MANUAL.fr.md) · 🇨🇳 [中文](USER_MANUAL.zh-CN.md) · 🇯🇵 [日本語](USER_MANUAL.ja.md) · 🇧🇷 [Português](USER_MANUAL.pt-BR.md)

# airtrap — Manual de Usuario

airtrap es un router Wi-Fi de bolsillo con filtrado **airgap-first** para televisores, consolas y dispositivos IoT. Siempre arranca sin conexión y solo accede a internet cuando tú lo permites.

---

## 1. Hardware compatible

- **ESP32-C3 SuperMini OLED** (`0.42"` `72×40` SSD1306) — placa principal; también funciona sin pantalla.
- **ESP32-C6** y **ESP32-S3** — sin pantalla (4 MB+ flash; aún no probadas en hardware real).
- **No compatibles:** ESP32 clásico, ESP32-S2, ESP32-C2, ESP32-H2.

---

## 2. Instalación del firmware

### Opción A — Web Flasher (recomendado, sin instalar nada)

1. Abre **[https://floppysoft.github.io/airtrap/](https://floppysoft.github.io/airtrap/)** en Chrome, Edge o Brave.
2. Conecta tu placa con un cable USB de **datos** (los cables solo de carga no funcionan).
3. Pulsa **Connect & Install** y selecciona el puerto serie.
   - **Placa nueva:** marca **Erase device**.
   - **Actualización:** déjalo desmarcado para conservar tu configuración.
4. El Web Flasher detecta automáticamente **ESP32-C3**, **ESP32-C6** o **ESP32-S3** e instala el firmware correspondiente.
5. **¿No conecta?** Mantén pulsado **BOOT**, pulsa **RST**, suelta **BOOT** e inténtalo de nuevo.

### Opción B — Flasheo manual

Descarga `airtrap-v*-<chip>-full.bin` desde [GitHub Releases](https://github.com/FloppySoft/airtrap/releases) y grábalo en el offset `0x0` con `esptool.py` u otra herramienta compatible.

---

## 3. Configuración inicial

1. Conecta tu teléfono o portátil a la red Wi-Fi:
   - **SSID:** `airtrap`
   - **Contraseña:** `airtrap!`
2. Abre **`http://airtrap.local/`** (o **`http://192.168.77.1/`** si `.local` no resuelve).
3. **Configura una contraseña de administrador** (*Options → Admin Security*). Viene desactivada para facilitar el primer arranque — actívala en redes compartidas.
4. **Configura tu Wi-Fi doméstico** (*Options → Upstream Wi-Fi*): pulsa **Scan**, elige tu router, escribe la contraseña y pulsa **Save AP**.
5. **Conecta y fija tu dispositivo objetivo** (TV, consola o gadget IoT) al Wi-Fi `airtrap` y asígnale el perfil **Target** en **Target Config**. Así obtienes:
   - el alias dinámico **`target.local`** (sigue los cambios de IP automáticamente),
   - **Training Mode** y
   - **Target Quicklinks**.

---

## 4. Interruptor de internet y controles

- **Cada arranque comienza sin internet (`OFFLINE_LOCAL`).** El tráfico local entre dispositivos sigue funcionando, pero nada sale a internet.
- **Activar/desactivar internet:** pulsa el botón físico **`BOOT`** (interruptor momentáneo en la SuperMini OLED). Al apagarlo, corta internet al instante.
- **Botón superior:** junto al indicador de estado también puedes activar o desactivar internet desde la web cuando el interruptor físico lo permita.
- **Opciones avanzadas (*Options*):**
  - *Persist internet state on reboot* — recuerda el estado de internet al reiniciar.
  - *Require hardware button to enable internet* — desmárcalo para activar internet solo desde la web (¡establece primero una contraseña de administrador!).
  - *Button GPIO* *(solo placas headless C6/S3)* — permite reasignar el pin del botón físico (rechaza pines USB reservados y cierra internet por seguridad al cambiar el pin).

---

## 5. Firewall, listas de bloqueo y Training Mode

En un arranque limpio la **política empieza vacía** para no bloquear nada sin tu permiso.

### Modos (*Firewall*)

- **Blocklist** — permite internet salvo IPs, CIDRs y dominios coincidentes. Usa **Exceptions (Whitelist)** para permitir subdominios concretos dentro de un dominio bloqueado.
- **Whitelist (Default-Deny)** — bloquea todo excepto lo que permitas explícitamente.
- **Reverse-DNS raw-IP check (PTR)** *(desactivado por defecto)* — comprueba conexiones directas por IP mediante DNS inverso contra la lista de bloqueo.

### Listas predefinidas

1. Abre **Firewall** y selecciona uno o varios presets (consolas, TVs, anuncios/telemetría).
2. Pulsa **Apply Filter Lists**.
3. Las listas grandes se compilan en tu navegador en el slot binario Policy v2 de 512 KiB (~18.000–20.000 dominios típicos).

### Training Mode

1. Conéctate a internet con un dispositivo objetivo **fijado**.
2. Activa **Training Mode** en **Firewall**.
3. Toda consulta DNS no coincidente del objetivo se **bloquea** y aparece en **Traffic**.
4. Haz clic en cada dominio en **Traffic** para permitirlo o bloquearlo y desactiva Training Mode al terminar.

### Copia de seguridad y restauración

Exporta e importa tus reglas desde **Firewall** en formato **JSON**, **TXT** o mediante el **portapapeles**. Usa la exportación binaria para políticas muy grandes.

---

## 6. Quicklinks y Target Config

- **Target Config** permite fijar dispositivos conectados (`target` / `phone` / `dev`) y personalizar el hostname objetivo (por defecto: `target.local`).
- **Quicklinks** guarda hasta 16 accesos directos HTTP/HTTPS locales (web, SSH, etc.) que siguen la IP del dispositivo fijado y comprueban si cada puerto está abierto.

---

## 7. Opciones de pantalla (OLED)

En placas con OLED, abre *Options → Display (OLED)*:

- **Screensaver (rotating AT logo)** — muestra el logotipo animado `AT` en reposo.
- **Traffic only (hide stats lines)** — usa las 5 líneas para el registro de tráfico en vivo (texto blanco sobre negro).
- **Show allowed traffic (`A:` prefix)** — muestra también las consultas DNS permitidas.

Si no se detecta pantalla OLED al arrancar, airtrap funciona sin pantalla y desactiva estas opciones automáticamente.

---

## 8. Solución de problemas y reinicio

- **Contraseña olvidada:** mantén pulsado el botón **`BOOT`** para restablecer de fábrica (borra configuración y contraseña).
- **Muestra `FAULT` / parpadeo rápido del LED:** revisa **Router Status** — suele ser un solapamiento de subred con `192.168.77.0/24` o un error de política.
- **Sin internet tras pulsar el botón:** verifica el SSID/contraseña en *Options → Upstream Wi-Fi* y comprueba que **Router Status** indique `ONLINE_FILTERED`.
- **El Web Flasher no conecta:** prueba otro cable USB de *datos*, cierra monitores serie o mantén **BOOT**, pulsa **RST** y suelta **BOOT** antes de pulsar **Connect & Install**.
- **Tras actualizar el firmware:** cambios importantes en la configuración pueden restablecer los ajustes una vez — exporta tus listas antes de actualizar.

---

## Más información

- [README.es.md](../../README.es.md) — resumen del proyecto
- [architecture.md](../../architecture.md) — arquitectura del sistema y firewall (inglés)
- [features.md](../../features.md) — detalles técnicos y seguridad (inglés)
- [DEV_MANUAL.md](DEV_MANUAL.md) — comandos de desarrollo y compilación (inglés)
