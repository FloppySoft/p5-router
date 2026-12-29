# p5-router (`P5R`)

A **PlayStation 5 focused downstream profile** of [airtrap](https://github.com/FloppySoft/airtrap), inheriting its fail-closed firewall, Policy v2 binary compiler, multi-ESP32 (`C3`/`C6`/`S3`) support, and OLED UI while maximizing flash space for future PS5 payloads.

## What Differs from Upstream `airtrap`

All PS5 customizations live under [`profiles/ps5/`](profiles/ps5/) and [`partitions.csv`](partitions.csv):

- **Branding & defaults:** SSID `P5R`, password `p5router`, admin UI `http://p5r.local/` (`http://192.168.77.1/`), target alias `ps5.local`, NVS namespace `ps5rtr`, shared `ATRP` policy magic.
- **Boot & OLED:** 2 s Ackbar `"IT'S A TRAP"` splash (no `"airtrap"` reveal) and restored rotating 3D `PS` idle logo (`profiles/ps5/src/ps_logo_3d.c`).
- **Presets & Quicklinks:** 9 starter Sony/PlayStation domains, curated PS5 block/allow presets (optional `magicstuffcl-ps4-ps5-adguard.txt` fetched via `npm run fetch:lists`), and 9 preconfigured PS5 homebrew quicklinks (`ShadowMount+`, `Payload Manager`, `Garlic Save Manager`, `Web File Manager`, `PS5 File Explorer`, `WebSRV`, `ELF Arsenal`, `Patch Manager`, `Neo Manager`).
- **Custom partition layout (4 MB flash — max payload space):**
  - `factory`: `0x0F0000` (960 KiB app)
  - `policy`: `0x100000`, size `0x020000` (2×64 KiB A/B Policy v2 slots)
  - `ext_data`: `0x120000`, size `0x2E0000` (**2.875 MiB** reserved for PS5 payload/exploit assets)
- **Hook stubs:** `profile_on_boot()` and `profile_register_http_routes()` (mounted before `/*` wildcards) are ready in `profiles/ps5/src/ps5_profile_hooks.c`.

## Supported Hardware

Built for the **ESP32-C3 SuperMini OLED** (`0.42"` `72×40` SSD1306), with headless builds for **ESP32-C3**, **ESP32-C6**, and **ESP32-S3** (4 MB+ flash; C6/S3 not yet hardware-tested; classic ESP32, S2, C2, and H2 are not supported).

## Quick Start

1. Flash from the **Web Flasher** (`https://floppysoft.github.io/p5-router/`) or grab `ps5-v*-full.bin` from Releases.
   - Switching from `airtrap` or older firmware? Check **Erase device** because partition offsets differ.
2. Join Wi-Fi **`P5R`** (password `p5router`) and open **`http://p5r.local/`**.
3. Set an admin password (*Options → Admin Security*), configure your home Wi-Fi (*Options → Upstream Wi-Fi*), and pin your PS5 under **Console (PS5) Config**.

## Development & Upstream Sync

All scripts in [`package.json`](package.json) default to `AIRTRAP_PROFILE=ps5` and `flash:policy` targets **`0x100000`**:

```bash
npm run fetch:lists
npm run verify
npm run flash
npm run flash:policy
```

Docs carried over from upstream `airtrap`:
- **[Developer Manual](docs/manual/DEV_MANUAL.md)** — full command reference, multi-board builds, and release pipeline.
- **[Architecture](architecture.md)** — components, firewall/DNS pipelines, A/B policy storage, and state machine.
- **[Features & Technical Guide](features.md)** — technical overview, security notes, and profile-pack hooks.

To pull updates from upstream `airtrap`:

```bash
git fetch upstream
git merge upstream/main
```

## License

[MITNC-1.1](LICENSE) (`LicenseRef-MITNC-1.1`, source-available). Third-party blocklists keep their own licenses; GPL-3.0 lists are fetched into gitignored `policy/assets/external/`.
