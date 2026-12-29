🇬🇧 [English](USER_MANUAL.md) · 🇩🇪 [Deutsch](USER_MANUAL.de.md) · 🇪🇸 [Español](USER_MANUAL.es.md) · 🇫🇷 [Français](USER_MANUAL.fr.md) · 🇨🇳 [中文](USER_MANUAL.zh-CN.md) · 🇯🇵 [日本語](USER_MANUAL.ja.md) · 🇧🇷 [Português](USER_MANUAL.pt-BR.md)

# airtrap — User Manual

airtrap is a pocket-sized, **airgap-first** Wi-Fi filter router for TVs, game consoles, and IoT devices. It always boots offline and only connects to the internet when you allow it.

---

## 1. Supported Hardware

- **ESP32-C3 SuperMini OLED** (`0.42"` `72×40` SSD1306) — primary target; also works without a screen attached.
- **ESP32-C6** & **ESP32-S3** — headless (4 MB+ flash; not yet tested on real hardware).
- **Not supported:** classic ESP32, ESP32-S2, ESP32-C2, ESP32-H2.

---

## 2. Flashing the Firmware

### Option A — Web Flasher (recommended, no install required)

1. Open **[https://floppysoft.github.io/airtrap/](https://floppysoft.github.io/airtrap/)** in Chrome, Edge, or Brave.
2. Plug in your board with a **data** USB cable (charge-only cables will not work).
3. Click **Connect & Install** and select the serial port.
   - **Fresh board:** check **Erase device**.
   - **Updating:** leave **Erase device** unchecked to keep your saved settings.
4. The Web Flasher automatically detects **ESP32-C3**, **ESP32-C6**, or **ESP32-S3** and installs the matching firmware.
5. **Board won't connect?** Hold **BOOT**, tap **RST**, release **BOOT**, and try again.

### Option B — Manual Binary Flash

Download `airtrap-v*-<chip>-full.bin` from [GitHub Releases](https://github.com/FloppySoft/airtrap/releases) and flash it at offset `0x0` with `esptool.py` or your preferred ESP flashing tool.

---

## 3. First-Time Setup

1. Connect your phone or laptop to the Wi-Fi network:
   - **SSID:** `airtrap`
   - **Password:** `airtrap!`
2. Open **`http://airtrap.local/`** (or **`http://192.168.77.1/`** if `.local` does not resolve).
3. **Set an admin password** (*Options → Admin Security*). Password protection starts disabled for easy first setup — turn it on before using airtrap on any shared network.
4. **Configure your home Wi-Fi** (*Options → Upstream Wi-Fi*): tap **Scan**, pick your router, enter its password, and click **Save AP**.
5. **Connect and pin your target device** (TV, console, or IoT gadget) to the `airtrap` Wi-Fi, then assign it the **Target** profile under **Target Config**. Pinning enables:
   - the dynamic **`target.local`** address (follows IP changes automatically),
   - **Training Mode**, and
   - **Target Quicklinks**.

---

## 4. Internet Kill Switch & Controls

- **Every boot starts offline (`OFFLINE_LOCAL`).** Local traffic between connected devices still works, but nothing can reach the internet.
- **Turn internet ON/OFF:** press the physical **`BOOT`** button (momentary toggle on the SuperMini OLED). Flipping it OFF immediately cuts internet access.
- **Top bar button:** next to the status badge you can also toggle internet ON/OFF from the web UI once the hardware switch permits it.
- **Optional overrides (*Options*):**
  - *Persist internet state on reboot* — remembers whether internet was ON across restarts.
  - *Require hardware button to enable internet* — uncheck to allow enabling internet purely from the web UI (set an admin password first!).
  - *Button GPIO* *(C6/S3 headless boards only)* — lets you remap the physical kill-switch pin (reserved USB pins are rejected; changing the pin fails closed and turns internet OFF).

---

## 5. Firewall, Blocklists & Training Mode

Fresh boots start with an **empty policy** so nothing is blocked until you choose.

### Modes (*Firewall*)

- **Blocklist** — allows internet traffic except matching IPs, CIDRs, and domains. Use **Exceptions (Whitelist)** to allow specific subdomains under a blocked parent domain.
- **Whitelist (Default-Deny)** — blocks everything except what you explicitly allow.
- **Reverse-DNS raw-IP check (PTR)** *(off by default)* — checks direct IP connections by reverse DNS against your blocklist.

### Preset Filter Lists

1. Expand **Firewall** and pick one or more presets (consoles, TVs, ads/telemetry).
2. Click **Apply Filter Lists**.
3. Large lists are compiled in your browser into the 512 KiB Policy v2 binary slot (~18,000–20,000 typical domains).

### Training Mode

1. Go online and make sure a target device is **pinned**.
2. Enable **Training Mode** under **Firewall**.
3. Every unmatched DNS request from the target is **blocked** and logged under **Traffic**.
4. Tap individual domains in **Traffic** to allow or block them, then turn Training Mode off when satisfied.

### Backup & Restore

Export and import your rules directly from **Firewall** as **JSON**, **plain TXT**, or via the **clipboard**. Use binary export for very large policies.

---

## 6. Quicklinks & Target Config

- **Target Config** lets you pin connected devices (`target` / `phone` / `dev`) and set a custom target hostname (default: `target.local`).
- **Quicklinks** stores up to 16 local HTTP/HTTPS shortcuts (web UI, SSH, etc.) that automatically follow the pinned target's IP address and probe whether each port is reachable.

---

## 7. Display (OLED) Options

On OLED-equipped boards, open *Options → Display (OLED)*:

- **Screensaver (rotating AT logo)** — switches to the animated `AT` logo when idle.
- **Traffic only (hide stats lines)** — dedicates all 5 lines to the live traffic log (white text on black).
- **Show allowed traffic (`A:` prefix)** — displays allowed DNS queries in addition to blocked ones.

If no OLED screen is detected at boot, airtrap runs headless automatically and disables these checkboxes.

---

## 8. Troubleshooting & Reset

- **Forgot admin password / locked out:** **long-press the `BOOT` button** to trigger a factory reset (clears saved settings and password).
- **Board shows `FAULT` / rapid LED blink:** check the status in **Router Status** — usually caused by an upstream Wi-Fi subnet overlap with `192.168.77.0/24` or a policy error.
- **No internet after pressing button:** verify your home Wi-Fi SSID/password under *Options → Upstream Wi-Fi* and confirm **Router Status** shows `ONLINE_FILTERED`.
- **Web Flasher cannot connect:** try another USB *data* cable, close serial monitors, or hold **BOOT**, tap **RST**, release **BOOT** before clicking **Connect & Install**.
- **After upgrading firmware:** major config changes may occasionally reset saved settings once — export your filter lists before major updates.

---

## Further Reading

- [README.md](../../README.md) — project overview
- [architecture.md](../../architecture.md) — system & firewall architecture
- [features.md](../../features.md) — technical feature summary & security notes
- [DEV_MANUAL.md](DEV_MANUAL.md) — developer commands & build guide
