# airtrap — Features & Technical Guide

The terse, technical reference. For the friendly introduction and quick start, see [README.md](README.md). For diagrams of the firewall pipeline, DNS decisions, tasks, and policy storage, see [architecture.md](architecture.md).

## Feature List

- **Fail-closed hardware kill switch** — boots offline (`OFFLINE_LOCAL`); upstream NAT requires physical toggle + configured uplink. Optional soft-switch and persisted-state overrides exist (see Security Notes).
- **Hybrid DNS + IPv4 firewall** — Blocklist mode (longest-suffix allow-exceptions & IP pinning) or strict Allowlist (default-deny). Dual A/B CRC-verified flash policy slots (`ATRP`, v2). On-device JSON builder: 1,024 domains / 16 KiB domain pool per section; browser/CLI binary compiler: full 512 KiB slot, lossless `?format=bin` round-trip.
- **Target Training Mode** — blocks all unmatched DNS queries from the pinned target; inspect and allow/block hosts one tap at a time.
- **Dynamic `<target>.local` alias** — unicast DNS resolves the target alias (editable in Admin UI) to the pinned target's live DHCP IP.
- **Quicklinks with live TCP auto-probe** — pin local web/SSH/service links (common ports: `80`/`443` web, `22` SSH) that follow the target MAC across IP changes.
- **Client profile pinning** — assign `phone` / `target` / `dev` profiles in one tap to isolate captive-portal behavior.
- **Export / Import filter lists** — client-side JSON, plain text, and clipboard export/import (zero extra firmware flash cost). Binary export for large policies.
- **OLED UX & animations** — live telemetry scroller, rotating 3D `AT` idle logo, non-blocking boot splash ending with a 1000 ms Bayer-dithered `airtrap` spotlight reveal (~51 B `.rodata`).
- **Fork-friendly profile packs** — customize branding, SSID, hostnames, policy magic, presets, OLED logos, boot splash, and optional HTTP endpoints (e.g. serving local payloads/exploits from the reserved `ext_data` partition) without modifying core code.

## Default Credentials & Security Notes

- **Wi-Fi AP SSID:** `airtrap` — **Password:** `airtrap!`
- **Admin UI:** `http://airtrap.local/` (or `http://192.168.77.1/`)
- **Target Alias:** `target.local` (once a target device is pinned)
- **Admin password:** not required initially (`pw_req = false`) for frictionless first boot. Enable **Require password for admin panel** and set a strong password under **Admin Security** before using on shared networks. Passwords are stored salted with **PBKDF2-HMAC-SHA256** (`pw_v2`).
- **Soft-switch & persistence (optional conveniences):** with `require_hw_switch = false`, the web UI can enable internet without the physical toggle; with `persist_internet_state = true`, online state is restored on boot. These trade the airgap guarantee for convenience — anyone with admin access can use them, so enable an admin password first.
- **Physical access is out of scope:** Secure Boot and flash encryption are disabled (they burn irreversible eFuses and complicate DIY flashing). With USB access, policy, config, and password hashes are readable and flash is rewritable. Production builders can enable `CONFIG_SECURE_BOOT` + `CONFIG_SECURE_FLASH_ENC_ENABLED`.

## Build & Flash

```bash
# Optional: download external community blocklists (including GPLv3 lists) into gitignored policy/assets/external/
npm run fetch:lists

# Compile starter neutral policy, bundle UI, build firmware, check flash size
npm run build:policy
npm run build

# Flash firmware & policy partition to ESP32-C3
npm run flash
npm run flash:policy
```

## Verification

```bash
npm run verify
```

Runs `build:policy`, JS unit tests, native C unit tests (`unity`), `esp32c3` firmware build + size check, E2E tests against the mock router, and `lint` (`check-js` + `cppcheck`).

## Community Blocklists & Licensing

This repository is released under the **MIT + No Capture License (MITNC-1.1)** (`LicenseRef-MITNC-1.1`, source-available). Fresh boots start with a **neutral empty policy** so nothing is blocked unexpectedly; curated presets for Sony PlayStation, Sony Bravia / Sony TVs, Google TV / Android TV Ads, LG webOS, Samsung Tizen, Roku / Fire TV, Nintendo / Xbox, and general ads/tracking are ready with one click in the Web UI.

Third-party **GPL-3.0** lists are **not redistributed verbatim in git**. Run `npm run fetch:lists` to download them into the gitignored `policy/assets/external/` directory before building if you want them merged locally into your firmware build. See [policy/assets/SOURCES.md](policy/assets/SOURCES.md) for upstream URLs and license notes.

## Forking & Customization (e.g. `ps5-router`)

Airtrap keeps downstream projects clean via compile-time **profile packs** under `profiles/<name>/`:

1. Copy `profiles/airtrap/` to `profiles/<your-fork>/`.
2. Customize `profile_config.h` (`PROFILE_AP_SSID`, `PROFILE_AP_PSK`, `PROFILE_ADMIN_HOSTNAME`, `PROFILE_DEFAULT_TARGET_ALIAS`, `PROFILE_NVS_NAMESPACE`, `PROFILE_POLICY_MAGIC`, `PROFILE_DEFAULT_PW_REQUIRED`).
3. Customize `ui_meta.json` and `presets.json` (title, target label, default quicklinks, hints, presets).
4. Optionally override weak C hooks in your fork source file:
   - `profile_boot_splash_active()` / `profile_boot_splash_render()`
   - `profile_idle_logo_start_angle()` / `profile_idle_logo_render()`
   - `profile_on_boot(const void *router_cfg)`
   - `profile_register_http_routes(void *httpd_handle)` (mount custom endpoints serving from the reserved `ext_data` partition at `0x230000`, size `0x1D0000`)
5. Build with `AIRTRAP_PROFILE=<your-fork>`!

## License

[MITNC-1.1](LICENSE) (`LicenseRef-MITNC-1.1`, source-available)
