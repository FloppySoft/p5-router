# airtrap — Developer Manual

Complete command reference for building, testing, flashing, customizing, and releasing airtrap.

For architecture diagrams see [architecture.md](../../architecture.md). For user-facing usage see [USER_MANUAL.md](USER_MANUAL.md). For licensing and security details see [features.md](../../features.md).

---

## 1. Prerequisites

- **Node.js** `>= 22.0.0` (tested with Node 22/24)
- **Python 3.12+** & **PlatformIO CLI** (`pio` in `PATH`) — installs ESP-IDF `5.5.0` via `espressif32@6.12.0`
- **Host C compiler** (`gcc`/`clang`) for native Unity unit tests
- **cppcheck** (installed automatically by PlatformIO or available on host) for `lint:c`

No `npm install` is required — all scripts use Node's built-in modules only.

---

## 2. `package.json` Command Reference

Every script defined in [package.json](../../package.json):

### Assets & Blocklists

| Command | Description |
|---|---|
| `npm run fetch:lists` | Runs `scripts/fetch-blocklists.mjs` to download external third-party blocklists (including GPL-3.0 lists) into the gitignored `policy/assets/external/` directory. Sources are listed in `policy/assets/SOURCES.md`. |
| `npm run build:ui` | Runs `scripts/build-ui.mjs`. Loads the active profile (`AIRTRAP_PROFILE`), merges any fetched external domains into presets, minifies/gzips `web/{index.html,style.css,app.js}`, checks the 96 KiB gzip budget, validates `policyMagic`, and writes `generated/ui_assets.h`. |
| `npm run build:policy` | Runs `scripts/compile-policy.mjs` to compile the profile's starter Policy v2 binary (`ATRP` magic, sorted reverse-label domain table + offset index, IEEE CRC32) into `generated/policy.bin`. |

### Build & Flash

| Command | Description |
|---|---|
| `npm run build` | Runs `build:ui`, builds the default `esp32c3` environment via `scripts/pio.mjs`, and runs `scripts/check-size.mjs` against the `1,179,648 B` (`0x120000`) factory partition limit. |
| `npm run build:raw` | Same as `build` but skips `build:ui` (faster when only C/C++ code changed). |
| `npm run flash` | Runs `npm run build` and uploads firmware to `esp32c3` (`pio run -e esp32c3 -t upload`). |
| `npm run flash:policy` | Compiles `generated/policy.bin` and flashes it directly to the `policy` partition at `0x130000` via `esptool.py` (leaves app firmware & NVS untouched). |
| `npm run monitor` | Opens the serial monitor (`pio device monitor` at `115200` baud). |
| `npm run board:info` | Queries flash ID/size on an attached `esp32c3` using `esptool.py flash_id`. |

### Release & Local Web Flasher

| Command | Description |
|---|---|
| `npm run prepare:release` | Runs `scripts/prepare-release.mjs`. Collects all built targets found in `.pio/build/<env>`, parses `partitions.csv` for offsets, merges single-file `airtrap-v<ver>-<env>-full.bin` images, writes unified multi-chip `manifest.json` (`new_install_prompt_erase: true`), copies `site/index.html`, and generates `SHA256SUMS.txt` into `dist/` and `_site/`. |
| `npm run serve:flasher` | Runs `scripts/serve-flasher.mjs` to serve `_site/` locally over Node HTTP for testing the ESP Web Tools flasher page (run `prepare:release` first). |

### Testing, Mock UI & Linting

| Command | Description |
|---|---|
| `npm run test:unit` | Runs all 20 native C unit test suites (`unity`) via `pio test -e native` (148 test cases). |
| `npm run test:unit:js` | Runs `node --test test/unit/js/*.test.mjs` (policy codec, `prepare-release` manifest/parser, and mock options contract tests). |
| `npm run dev:ui` | Starts `scripts/mock-router.mjs` (default `http://127.0.0.1:8088`, password `admin1234`) so you can develop and inspect the web UI without hardware. |
| `npm run test:e2e:mock` | Starts an ephemeral mock router and runs `test/e2e/api-auth.test.mjs` and `test/e2e/portal-and-links.test.mjs` against it (`scripts/run-e2e-mock.mjs`). |
| `npm run test:e2e` | Runs `node --test test/e2e/*.test.mjs` (including live DNS/policy filtering tests — configure `E2E_TARGET` for a real router). |
| `npm run lint:js` | Runs `scripts/check-js.mjs` (syntax validation across all JS/MJS files). |
| `npm run lint:c` | Runs `pio check -e esp32c3 --skip-packages` (`cppcheck`: warning, style, performance, portability). |
| `npm run lint` | Runs `lint:js` followed by `lint:c`. |
| `npm run verify` | Full CI gate: `build:policy && test:unit:js && test:unit && build && test:e2e:mock && lint`. |

---

## 3. Multi-Board Builds (`esp32c3`, `esp32c6`, `esp32s3`)

`platformio.ini` defines three firmware environments sharing `sdkconfig.defaults` plus per-target overrides (`sdkconfig.<env>.defaults`) and board headers (`boards/<board_id>/board_pins.h`):

| Env | Board Header | OLED | Kill Switch GPIO | Configurable via UI | Flash Mode |
|---|---|---|---|---|---|
| `esp32c3` *(default)* | `boards/esp32c3_supermini_oled/` | Auto-detect (`GPIO 5/6`) | `GPIO 9` | No (`0`) | `qio` |
| `esp32c6` | `boards/esp32c6_headless/` | Off (`0`) | `GPIO 9` | Yes (`1`) | `dio` |
| `esp32s3` | `boards/esp32s3_headless/` | Off (`0`) | `GPIO 0` | Yes (`1`) | `dio` |

Build, check size, and flash a specific target:

```bash
# Build + size check
node scripts/pio.mjs run -e esp32c6 && node scripts/check-size.mjs esp32c6
node scripts/pio.mjs run -e esp32s3 && node scripts/check-size.mjs esp32s3

# Upload firmware to a specific target
node scripts/pio.mjs run -e esp32c6 -t upload

# Flash Policy v2 partition to a specific target
npm run build:policy
node scripts/pio.mjs pkg exec -p tool-esptoolpy -- esptool.py --chip esp32c6 write_flash 0x130000 generated/policy.bin
```

> **Note (`esp32s3`):** PlatformIO's `esp32-s3-devkitc-1` metadata defaults to `8MB` flash while `sdkconfig.defaults` builds a `4MB` image, printing a harmless mismatch warning. The `4MB` image works on 4 MB, 8 MB, and 16 MB boards.

---

## 4. Environment Variables

| Variable | Default | Used by | Purpose |
|---|---|---|---|
| `AIRTRAP_PROFILE` | `airtrap` | `build-ui`, `compile-policy`, `pio-profile.py`, `mock-router`, `prepare-release` | Selects which folder under `profiles/<name>/` to build/serve. |
| `MOCK_PORT` | `8088` | `mock-router.mjs` | Listening port for `npm run dev:ui`. |
| `MOCK_ADMIN_PASSWORD` | `admin1234` | `mock-router.mjs` | Admin login password for the mock server. |
| `E2E_TARGET` | — | `test/e2e/*.test.mjs` | Target URL (e.g. `http://192.168.77.1`) for live E2E tests. |
| `E2E_ADMIN_PASSWORD` | — | `test/e2e/*.test.mjs` | Admin password used by E2E tests. |
| `RELEASE_TAG` | `package.json` version | `prepare-release.mjs` | Overrides the release version string (leading `v` stripped). |

---

## 5. Partition Layout (`partitions.csv`)

| Name | Offset | Size | Purpose |
|---|---|---|---|
| `nvs` | `0x9000` | `0x5000` (20 KiB) | Config, password hash (`pw_v2`), training flag |
| `factory` | `0x10000` | `0x120000` (1.125 MiB) | App firmware (`check-size.mjs` enforces limit) |
| `policy` | `0x130000` | `0x100000` (1 MiB) | Dual A/B `512 KiB` Policy v2 flash slots |
| `ext_data` | `0x230000` | `0x1D0000` (1.81 MiB) | Reserved for fork payloads/assets |

---

## 6. Asset Helper Scripts (Python)

These helper scripts regenerate checked-in SVG assets in `docs/assets/`:

```bash
python3 scripts/compose_hero.py    # Inlines docs/assets/airtrap-oled-animated.svg into airtrap-hero.svg
python3 scripts/compose_boards.py  # Combines docs/*.svg into compact docs/assets/supported-boards.svg
```

---

## 7. Automated Releases & GitHub Pages

[`.github/workflows/release.yml`](../../.github/workflows/release.yml) runs on any `v*.*.*` tag push (or manual `workflow_dispatch`):

1. **`verify-host`:** caches & runs `npm run fetch:lists`, builds `policy.bin` + UI assets, runs JS unit tests, native C unit tests, mock E2E tests, and `lint:js`.
2. **`build-targets` (matrix: `esp32c3`, `esp32c6`, `esp32s3`):** builds firmware, checks flash size per chip, and runs `lint:c` on `esp32c3`.
3. **`release-and-stage`:** runs `scripts/prepare-release.mjs`, publishes `dist/*` to the GitHub Release (on tags), and uploads `_site/` as a Pages artifact.
4. **`deploy-pages`:** deploys `_site/` to GitHub Pages (`github-pages` environment — must allow `v*` tags in repository settings).

To cut a release:

```bash
# Bump version in package.json and platformio.ini (-DPROJECT_VER=...), commit, then:
git tag v0.2.0
git push origin main --tags
```

*(Note: when `router_config_t` changes size, existing `cfg_v2` NVS blobs reset to defaults once on upgrade — mention this in the release notes.)*

---

## 8. Creating a Fork / Profile Pack

1. Copy `profiles/airtrap/` to `profiles/<your-fork>/`.
2. Edit `profile_config.h` (`PROFILE_AP_SSID`, `PROFILE_AP_PSK`, `PROFILE_ADMIN_HOSTNAME`, `PROFILE_DEFAULT_TARGET_ALIAS`, `PROFILE_NVS_NAMESPACE`, `PROFILE_POLICY_MAGIC`, `PROFILE_DEFAULT_PW_REQUIRED`).
3. Edit `ui_meta.json`, `presets.json`, and starter policy JSON files.
4. Optionally add a C source file implementing weak hooks (`profile_boot_splash_*`, `profile_idle_logo_*`, `profile_on_boot`, `profile_register_http_routes`) — discovered automatically by `CMakeLists.txt` and `scripts/pio-profile.py`.
5. Build with `AIRTRAP_PROFILE=<your-fork> npm run build`.
