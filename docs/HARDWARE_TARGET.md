# Target Hardware Reference: ESP32-C3 OLED 0.42"

> **Status:** Chip, flash, and USB verified on real hardware; OLED/LED/switch pinout checks pending.  
> **Primary reference:** [espboards.dev/esp32/esp32-c3-oled-042/](https://www.espboards.dev/esp32/esp32-c3-oled-042/)  
> **Firmware pin map source of truth:** `components/esp_app/include/board_config.h`

---

## 1. Core Specifications

| Property | Value | Notes |
|---|---|---|
| MCU | Espressif ESP32-C3 | 32-bit RISC-V single-core, up to 160 MHz |
| SRAM | 400 KB | No external PSRAM; includes cache allocation |
| Flash | 4 MB SPI Flash | Flash mode `QIO`, boot mode `QIO` |
| Wireless | 2.4 GHz Wi-Fi (802.11 b/g/n), Bluetooth 5.4 LE | Ceramic antenna; BT disabled in this project |
| Dimensions | 25 × 20.5 mm | 16 broken-out pins, 2.54 mm pitch |
| Power / Regulator | `ME6211` 3.3 V LDO via `1N5819` Schottky from USB `VBUS` | Feeding `5V` also back-feeds USB `VBUS` |
| USB / Serial | **Native ESP32-C3 USB-Serial/JTAG** (`303a:1001`, `/dev/ttyACM0`) | Verified via `lsusb` + `esptool.py flash_id` (not `CP2102`) |
| Chip / Revision | `ESP32-C3 (QFN32)` rev `v0.4`, 40 MHz crystal | Verified via `esptool.py flash_id` |
| Embedded Flash | `4 MB` (`XMC`, Mfg `0x20`, Device `0x4016`) | Verified via `esptool.py flash_id` |
| MAC Address | `64:e8:33:ac:a5:24` | Verified via `esptool.py flash_id` |
| Onboard Display | 0.42" monochrome OLED, **72 × 40** px | SSD1306-compatible over I²C (`0x3C`, `GPIO5` SDA / `GPIO6` SCL), **verified offsets: `col=30`, `row=12` (`0xD3 0x0C`)**, `0xAD 0x30` internal IREF |
| Onboard Button | `BOOT` on `GPIO9` | Pressed = LOW, 10 kΩ pull-up; strapping pin |
| Onboard LED | Blue LED on `GPIO8` | Active-LOW to 3.3 V through 4.7 kΩ, 10 kΩ pull-up; strapping pin |

### PlatformIO Target Settings

| Setting | Value |
|---|---|
| `platform` | `espressif32` (pin exact version in `platformio.ini`) |
| `board` | `esp32-c3-devkitm-1` |
| `framework` | `espidf` (pin 5.5.x) |
| `board_build.flash_mode` | `qio` |
| `upload_speed` | `921600` |
| `monitor_speed` | `115200` |

> **Manual download mode:** Hold `BOOT` (`GPIO9`), press/release `RST` (or plug in USB), then release `BOOT`.

---

## 2. Complete 16-Pin Table

Derived from the `espboards.dev` pinout table (based on ESP32-C3 Series Datasheet v2.4):

| Pin | GPIO | Labels | Status | Capabilities | Hardware Notes |
|---:|---|---|---|---|---|
| 1 | — | `5V` / `VUSB` | Power | — | USB `VBUS` (JP2 pin 1, square pad), before `1N5819` Schottky feeding `ME6211` 3.3 V LDO |
| 2 | — | `GND` | Ground | — | Ground (JP2 pin 2, silk `GD`) |
| 3 | — | `3V3` | Power | — | 3.3 V output from `ME6211` LDO (JP2 pin 3, silk `V3`) |
| 4 | `GPIO20` | `IO20` / `RX` | UART | UART, PWM | `U0RXD` (silk `RX`) — keep free for serial console/flashing |
| 5 | `GPIO21` | `IO21` / `TX` | UART | UART, PWM | `U0TXD` (silk `TX`) — keep free for serial console/flashing |
| 6 | `GPIO2` | `IO2` / `A2` | Strapping | ADC1_CH2, PWM | Floating by default; Espressif recommends pull-up against reset glitches |
| 7 | `GPIO1` | `IO1` / `A1` | **Safe** | ADC1_CH1, PWM | Freely assignable; no boot/system duties |
| 8 | `GPIO0` | `IO0` / `A0` | **Safe** | ADC1_CH0, PWM | Freely assignable; no boot/system duties |
| 9 | `GPIO10` | `IO10` | **Safe** | PWM | Freely assignable general-purpose GPIO (JP1 pin 1, square pad) |
| 10 | `GPIO9` | `IO9` / `SCL` | Strapping | I²C, PWM | **BOOT button** (pressed = LOW, 10 kΩ pull-up). **Not** connected to onboard OLED |
| 11 | `GPIO8` | `IO8` / `SDA` | Strapping | I²C, PWM | **Onboard blue LED** (active-LOW via 4.7 kΩ, 10 kΩ pull-up). **Not** connected to onboard OLED |
| 12 | `GPIO7` | `IO7` / `SS` | Strapping | SPI, PWM | Arduino default SPI SS; strapping pin |
| 13 | `GPIO6` | `IO6` / `MOSI` | Strapping | I²C, SPI, PWM | **Onboard OLED I²C SCL**, 4.7 kΩ pull-up to 3.3 V |
| 14 | `GPIO5` | `IO5` / `A5` / `MISO` | Strapping | ADC2_CH0, I²C, SPI, PWM | **Onboard OLED I²C SDA**, 4.7 kΩ pull-up to 3.3 V (`ADC2` unusable alongside Wi-Fi) |
| 15 | `GPIO4` | `IO4` / `A4` / `SCK` | Strapping | ADC1_CH4, SPI, PWM | Arduino default SPI SCK |
| 16 | `GPIO3` | `IO3` / `A3` | **Safe** | ADC1_CH3, PWM | Freely assignable; no boot/system duties |

### Free Non-Strapping GPIOs (No Boot / System Role)
- `GPIO0` (`ADC1_CH0`)
- `GPIO1` (`ADC1_CH1`)
- `GPIO3` (`ADC1_CH3`)
- `GPIO10` (general-purpose PWM — recommended default for external toggle switch)

---

## 3. Project Pin Assignment

| Project Function | Assigned GPIO | Pull / Polarity | Notes |
|---|---|---|---|
| OLED I²C SDA | `GPIO5` | Onboard 4.7 kΩ pull-up to 3.3 V | Shared I²C bus permitted |
| OLED I²C SCL | `GPIO6` | Onboard 4.7 kΩ pull-up to 3.3 V | Shared I²C bus permitted |
| Physical Internet Toggle Button | **`GPIO9`** (`BOOT`) | Active-LOW, 10 kΩ pull-up; **momentary press toggles latched ON/OFF** (always boots `OFF`) | Holding during reset/power-on still enters ROM download mode |
| Optional External Latching Switch | `GPIO10` | Free non-strapping pin (spare) | Switch `BOARD_NET_SWITCH_GPIO=10`, `ACTIVE_HI=1`, `IS_MOMENTARY=0` in `board_config.h` |
| Status LED (optional) | `GPIO8` | Active-LOW (ON = drive LOW) | Do not pull hard LOW externally during reset |
| Serial Console / Flash | `GPIO20` / `GPIO21` | Default UART0 | Keep unconnected externally |

---

## 4. Known Documentation Discrepancies

1. **OLED pins (`GPIO5`/`GPIO6` vs `GPIO8`/`GPIO9`):**  
   The `espboards.dev` pinout table (drawn from ESP32-C3 Datasheet v2.4) explicitly states the onboard OLED is wired to **`GPIO5` (SDA) / `GPIO6` (SCL)** and explicitly warns that `GPIO8`/`GPIO9` are *not* the OLED. An older "Good to know" prose blurb on the same page mistakenly still says `GPIO8`/`GPIO9`. Hardware continuity / I²C scan still required once the board is in hand.
2. **USB connector & bridge chip:**  
   The `espboards.dev` spec table lists **Micro-USB + `CP2102`**, whereas many retail "ESP32-C3 SuperMini 0.42" OLED" boards ship with **USB-C + native ESP32-C3 USB Serial/JTAG**. Confirm on the actual PCB before finalizing serial/console `sdkconfig` flags.
3. **OLED controller & window offset:**  
   The physical glass exposes **72 × 40** pixels inside a larger SSD1306-class RAM map (typically `128 × 64`). Use explicit column/row offsets verified with a border/corner pattern. I²C address `0x3C` is standard for 01Space-style boards but not explicitly listed on `espboards.dev`.

---

## 5. Physical Bring-Up Checklist (Update In Place When Board Arrives)

- [x] Confirm USB connector type and bridge: **native ESP32-C3 USB-Serial/JTAG (`303a:1001`, `/dev/ttyACM0`)** — NOT `CP2102`.
- [x] Read flash chip ID & capacity via `esptool`: **`ESP32-C3 rev v0.4`, Embedded Flash `4MB` (`XMC`, Mfg `20`, Dev `4016`), MAC `64:e8:33:ac:a5:24`**.
- [x] I²C OLED probe succeeded at **`0x3C`** on **`GPIO5` (SDA) / `GPIO6` (SCL)** (boot log: `OLED initialized at 0x3C (72x40)`).
- [x] Verified exact OLED window alignment via border/ruler photo: **`BOARD_OLED_COL_OFFSET = 30`**, **`BOARD_OLED_ROW_OFFSET = 12`** (`0xD3 0x0C`), with **`0xAD 0x30`** (internal IREF). All 4 edges `(0,0)–(71,39)` razor-sharp with zero clipping.
- [x] Firmware + starter policy flashed & booted cleanly (`OFFLINE_LOCAL`, `policy slot=1 gen=1`, `SoftAP SSID=PS5-LOCAL`, `min heap=198,572 B`, `ap=0x3fc9fef4 sta=0x3fca01fc`).
- [ ] Visually verify `GPIO8` blue LED polarity (should be OFF in `OFFLINE_LOCAL`).
- [ ] Wire & test physical toggle switch on `GPIO10` (confirm open-circuit reads **OFF** / `SW:0` on OLED).
- [ ] Record seller/model, PCB markings, and attach board photo reference.
- [ ] Measure supply stability (`3V3` rail) during Wi-Fi TX bursts + OLED active.
