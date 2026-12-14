# Waveshare ESP32-S3-Touch-AMOLED-1.75C: Project Knowledge Base

Last researched: 2026-11-15. Nothing here has been built or run on hardware yet.

Every fact carries a status:

- **[V]** verified against a primary source (vendor page, vendor wiki, Espressif docs or registry)
- **[S]** taken from the sibling board (non-C `ESP32-S3-Touch-AMOLED-1.75`) or a third party; likely but unconfirmed for the 1.75C
- **[A]** assumption or general ESP-IDF knowledge; confirm before relying on it

---

## 1. Decisions

| Topic | Decision | Why |
|---|---|---|
| Framework | ESP-IDF (FreeRTOS) | Only framework with a vendor BSP for this board. Wi-Fi and BLE stacks need an RTOS. |
| Language | C for drivers and board glue, C++ allowed for application code | BSP, LVGL and all chip drivers are C. ESP-IDF builds C and C++ side by side. |
| UI | LVGL via the vendor BSP | The BSP already brings it in. |
| Firmware base | Meta's Muse Gadget ESP32 SDK (`facebookincubator/muse-gadget-sdk`, `esp32/`) | Official SDK with a ready profile for this exact board (`devices/sdkconfig.muse-waveshare-s3-175c`): avatar UI, push-to-talk, captions, settings, battery [V]. See `apps/muse/DESIGN.md`. 2026-12-07: per app, in the lab: the `muse` app is the SDK; other apps are plain ESP-IDF projects on the vendor BSP, started from `apps/_template`. |
| ESP-IDF version | **v6.0.3**, pinned | The Muse SDK states "Other versions aren't supported" and its CI builds with `espressif/idf:v6.0.3` [V]. Replaces the earlier v5.5.x choice (2026-11-29). |
| Host | macOS, EIM via Homebrew | Espressif's documented install route. |
| Editor | VS Code + ESP-IDF extension (optional) | Waveshare's recommendation; `idf.py` on the command line is enough. |
| Build flow | ESP-IDF's native CMake build, driven by `idf.py` | See section 1.1. |

### 1.1 Build flow

**Decision: the stock ESP-IDF CMake + Ninja build via `idf.py`, with the IDF version pinned in two places: EIM locally and the `espressif/idf:vX.Y.Z` Docker image in CI.**

What the ESP-IDF build does beyond compiling, and what any replacement would have to rebuild:

- Kconfig / menuconfig → `sdkconfig` → generated `sdkconfig.h` [V]
- IDF Component Manager: resolves `idf_component.yml` (the BSP is delivered this way) and writes `dependencies.lock` [V]
- linker fragment generation (ldgen) for IRAM/flash placement [A]
- separate bootloader sub-build, partition table generation, esptool flash arguments [A]

The vendor BSP, the vendor examples and the a3d reference project all ship as ESP-IDF CMake components or projects [V]. Using the native build means they work unchanged.

Pinning and reproducibility:

| Layer | Pin | Status |
|---|---|---|
| ESP-IDF and toolchain, local | `eim install -i v6.0.3`, or the SDK's documented `git clone -b v6.0.3 --recursive …` + `install.sh` | [V] |
| ESP-IDF and toolchain, CI | `espressif/idf:v6.0.3` Docker tag (exists on Docker Hub, checked 2026-11-29) | [V] |
| Components (BSP, LVGL, drivers) | `dependencies.lock`, committed | [V] |
| Config | `sdkconfig.defaults`, committed | [V] |

CI: `espressif/esp-idf-ci-action@v1` with `esp_idf_version: v6.0.3` and `target: esp32s3`, as the Muse SDK's own workflow does [V]. Its `esp_idf_version` input takes Docker Hub tags [V].

The Muse SDK builds boards by chaining sdkconfig overlays: `-DSDKCONFIG_DEFAULTS="sdkconfig.defaults;devices/sdkconfig.muse;devices/sdkconfig.muse-waveshare-s3-175c"`, wrapped by `tools/muse/board.sh build s3` [V]. This is still the plain ESP-IDF CMake flow above.

Host-side testing: the Muse SDK has a desktop UI simulator (`esp32/simulator/`: CMake + SDL, no ESP-IDF needed) that compiles the production UI and avatar renderer. It draws a 412 × 412 SenseCAP Watcher window, not this board's 466 × 466 [V].

An optional `Makefile` or `justfile` can wrap common `idf.py` commands. It must not replace them.

#### Rejected build flows

| Option | Reason |
|---|---|
| Bazel | No maintained ESP-IDF rules found. `simonhorlick/bazel_esp32` targets Arduino and is about eight years old. The one current Bazel-based ESP32-S3 project found (GizClaw/gizos) keeps ESP-IDF's CMake components and an external IDF checkout; Bazel orchestrates and does not replace the IDF build [V]. Bazel would have to either shell out to `idf.py` (adding a layer for no gain) or reimplement Kconfig, ldgen, the bootloader build and the component manager. Revisit only if this becomes part of a larger Bazel monorepo. |
| PlatformIO (`espidf` framework) | Works, but Espressif states it does not maintain ESP-IDF support in PlatformIO [V]. Official IDF support lags upstream: platform 6.12.0 added 5.5 and 6.13.0 added 5.5.3 [V]. It adds a second config layer (`platformio.ini`) on top of sdkconfig and the component manager. |
| Plain CMake without `idf.py` | Possible because `idf.py` is a wrapper around CMake [V], but you lose `flash`, `monitor`, `menuconfig` and component manager integration for no gain. |
| Meson, Make, SCons | No ESP-IDF support. The GNU Make build was removed after v4.x [A]. |

### Rejected options

| Option | Reason |
|---|---|
| Zephyr | No upstream board definition or CO5300 display driver found. Would mean writing display, touch and devicetree support from scratch. Revisit only if cross-vendor portability becomes a requirement. |
| Bare metal (no RTOS) | Gives up Wi-Fi and BLE in practice, and the board runs display, touch, audio and network concurrently. |
| Arduino | Officially supported, but it wraps ESP-IDF with less control over sdkconfig, partitions and components. Fine for a quick hardware smoke test. |
| Rust (`esp-hal`, no_std) | `esp-hal` reached 1.0 in October 2025, but the ESP32-S3 is Xtensa and needs the forked compiler installed with `espup`. The 1.0 stable surface is small (init, GPIO, UART and a few core drivers); the rest sits behind an `unstable` feature. No BSP for this board, so CO5300, CST9217, AXP2101 and the audio chain would be your own work. |
| Rust (`esp-idf-hal`, std) | Workable, but you would wrap the C BSP through FFI for little gain. |
| ESPHome | A community config exists for the non-C sibling. Good for Home Assistant gadgets, not for custom firmware. |

---

## 2. Hardware

### 2.1 Bill of materials

| Function | Part | Bus | Status |
|---|---|---|---|
| SoC | ESP32-S3R8, dual-core Xtensa LX7, 240 MHz | n/a | [V] |
| RAM | 512 KB SRAM + 8 MB PSRAM (in-package) | n/a | [V] |
| Flash | 32 MB NOR | SPI | [V] |
| Display | 1.75" round AMOLED, 466 × 466, 16.7M colours, driver CO5300 | QSPI | [V] |
| Touch | CST9217 capacitive | I2C | [V] |
| Audio codec (playback) | ES8311 | I2C + I2S | [V] |
| Audio ADC (mics) | ES7210, dual-mic array | I2C + I2S | [V] |
| Speaker | built in | via ES8311 | [V] |
| PMIC | AXP2101, charging and battery management | I2C | [V] |
| Battery | 3.7 V Li-ion, MX1.25 2-pin header | n/a | [V] |
| IMU | QMI8658, 6-axis | I2C | [V] |
| Radio | 2.4 GHz Wi-Fi b/g/n, Bluetooth 5 LE, onboard antenna | n/a | [V] |
| USB | Type-C to the ESP32-S3's own USB (flash + logs) | n/a | [V] |
| Buttons | PWR (programmable), BOOT | GPIO | [V] |
| Expansion | I2C, UART, USB and GPIO as solder pads (no header) | n/a | [V] |
| Case | CNC aluminium | n/a | [V] |

### 2.2 Open hardware questions

Resolve these from the schematic (link in section 9) and record the answers here.

| Question | What the sources say |
|---|---|
| Is there an RTC chip? | Product comparison table marks RTC as absent on the 1.75C. Wiki intro says the board "integrates" an RTC but names no chip. The non-C sibling has a PCF85063. |
| Is there a TF (microSD) slot? | Comparison table marks TF as absent on the 1.75C. Wiki does not mention one. The BSP still pulls in FATFS. |
| Which variant do I own? | SKUs include standard, with-battery and GPS (LC76G) versions. Note yours here: `________` |
| I2C addresses of each chip | Not published on the wiki. Run an I2C scan and record. |

### 2.3 Pin map

Source: `include/bsp/esp32_s3_touch_amoled_1_75c.h` in BSP v3.0.0, downloaded from the component registry on 2026-11-15 [V]. Not yet checked against the schematic.

| Signal | GPIO (1.75C, BSP 3.0.0) | Sibling (non-C) |
|---|---|---|
| I2C SDA (shared bus) | 15 | 15 |
| I2C SCL (shared bus) | 14 | 14 |
| Touch INT | 11 | 11 |
| Touch RST | **2** | 40 |
| I2S LRCLK (`BSP_I2S_LCLK`) | 45 | 45 |
| I2S BCLK (`BSP_I2S_SCLK`) | 9 | |
| I2S MCLK | 16 | |
| I2S DOUT (to ES8311) | 8 | |
| I2S DIN (from ES7210, `BSP_I2S_DSIN`) | 10 | |
| LCD QSPI CS | 12 | |
| LCD QSPI SCLK (`BSP_LCD_PCLK`) | 38 | |
| LCD QSPI D0..D3 | 4, 5, 6, 7 | |
| LCD RST | 1 | |
| LCD TE | 13 (Muse SDK board file; not in BSP) [V] | |
| LCD backlight | none (`GPIO_NUM_NC`, AMOLED) | |
| PA enable (`BSP_POWER_AMP_IO`) | 46 | |
| PWR button (top, right side) | AXP2101 PWRON, and through a BSS138 inverter to **GPIO 3** (high while held) [V, Muse SDK board file] | on the non-C sibling, read only from the PMU key latch |
| BOOT button (bottom, right side) | **GPIO 0**, active low [V, Muse SDK board file] | 0 |

The Muse SDK uses PWR (top) as push-to-talk and BOOT (bottom) as sleep/wake, power off (1.5 s hold) and Bluetooth setup (double press). A long PWR hold makes the PMU cut power; the SDK guards against that during a talk [V].

What else the BSP 3.0.0 source shows [V]:

- Capability flags: `BSP_CAPS_BUTTONS 0`, `BSP_CAPS_IMU 0`, `BSP_CAPS_SDCARD 0`; display, touch, audio, speaker and mic are 1. Buttons, IMU and SD card are not wrapped by the BSP.
- There is no AXP2101 driver or call in the BSP. Battery and charge status need your own driver.
- AXP2101 rails, read by sleepcast at boot (I2C 0x34, registers 0x80 and 0x90): DCDC `01`, LDO `01`, so only DCDC1 (VCC3V3) and ALDO1 (A3V3, the codecs) on [V] (2026-12-07). The PMU keeps these settings across flashes and chip erases until power is removed; whether they're its power-on defaults is [A]. 2026-12-13: they aren't. That board had run Muse, which switches the rest off; a second board, straight from Waveshare's demo, read DCDC `0f`, LDO `ff`, and `01` in 0x91: all on [V]. Every app now keeps only those two (`components/lab_pmu`).
- `bsp_audio_init(NULL)` sets up I2S as 16-bit mono duplex at **22050 Hz**. To use a different rate, pass your own `i2s_std_config_t`.
- I2C defaults to port 1 at 400 kHz; I2S defaults to port 1.
- The panel init calls `esp_lcd_panel_set_gap(panel, 0x06, 0)`, and `display.h` has `BSP_LCD_BIGENDIAN (0)`.
- LVGL runs through `esp_lvgl_adapter` (~0.6) with a 50-line double draw buffer.
- Dependencies: `esp_codec_dev ~1.5`, `esp_lcd_co5300`, `esp_lcd_panel_io_additions ^1`, `esp_lvgl_adapter ~0.6`, `lvgl >=8,<10`, `usb ^1.0.0`, `esp_lcd_touch_cst9217`, `idf >=5.5`.

The I2C bus is shared by touch, PMIC, IMU and codecs [S].

---

## 3. Software stack

```
application (C / C++)
        |
      LVGL
        |
vendor BSP: waveshare/esp32_s3_touch_amoled_1_75c
        |
esp_lcd (CO5300 QSPI) | touch (CST9217) | esp_codec_dev (ES8311, ES7210) | AXP2101 | QMI8658
        |
ESP-IDF v6.0.3  (FreeRTOS, Wi-Fi, BLE, drivers)
        |
ESP32-S3R8
```

### 3.1 Vendor BSP

- Registry name: `waveshare/esp32_s3_touch_amoled_1_75c`, version 3.0.0, target `esp32s3` [V]
- Source: `github.com/waveshareteam/Waveshare-ESP32-components`, path `bsp/esp32_s3_touch_amoled_1_75c` [V]
- Has 8 dependencies, listed in section 2.3 [V]
- API follows the esp-bsp convention: `bsp_i2c_init()`, `bsp_i2c_get_handle()`, `bsp_audio_init()`, `bsp_audio_codec_speaker_init()`, `bsp_audio_codec_microphone_init()`, `bsp_spiffs_mount()`, `bsp_display_start()`, `bsp_display_start_with_config()`, `bsp_display_get_input_dev()`, `bsp_display_lock()`, `bsp_display_unlock()` [V]
- The pin definitions for section 2.3 live in the BSP's main header.

### 3.2 Vendor examples

- Repo: `github.com/waveshareteam/ESP32-S3-Touch-AMOLED-1.75C` with ESP-IDF and Arduino examples plus firmware releases [V]
- Use the example `sdkconfig` and partition table as the reference for flash and PSRAM settings.

---

## 4. macOS toolchain

### 4.1 One-time setup

```bash
# prerequisites
brew install libgcrypt glib pixman sdl2 libslirp dfu-util cmake python

# Espressif Installation Manager (CLI)
brew tap espressif/eim
brew install eim

# pinned ESP-IDF
eim install -i v6.0.3
```

EIM prints how to activate the environment when it finishes. Record the exact activation command here once known: `________`

Python 3.10 is the minimum for ESP-IDF [V].

### 4.2 Project bootstrap

**2026-12-07, the lab:** the Muse app builds with `tools/lab muse build` (`apps/muse/DESIGN.md` §6). A standalone app starts with `tools/lab new <name>`, which copies `apps/_template`: this bootstrap already done, with `idf: ">=6.0"` and the BSP `^3.0.0`. The steps below are what it replaces.

```bash
idf.py create-project amoled175c-app
cd amoled175c-app
idf.py set-target esp32s3
idf.py add-dependency "waveshare/esp32_s3_touch_amoled_1_75c^3.0.0"
idf.py build
```

### 4.3 Flash and monitor

```bash
ls /dev/cu.usbmodem*                 # find the port
idf.py -p /dev/cu.usbmodemXXXX flash monitor
```

- Exit the monitor with `Ctrl-]`.
- If the board does not enumerate: hold BOOT, tap PWR or replug, release BOOT. This forces download mode [A].
- The USB port is the SoC's native USB, so no CH34x or CP210x driver should be needed [A].

### 4.4 Debugging

The ESP32-S3 has a built-in USB Serial/JTAG controller. If the Type-C port is wired to it, `idf.py openocd` and `idf.py gdb` work over the same cable with no probe [A]. Confirm against the schematic.

---

## 5. Repository layout (proposed)

**2026-12-07: done as the lab.** An app is `apps/<name>/` (`apps/README.md`), started from `apps/_template`, which has this layout with `idf: ">=6.0"`, its `sdkconfig` generated in `build/<name>/`, and the partition table of the lab's flash contract (`docs/FLASH_MAP.md`). The proposal below is kept as it was.

```
.
├── CMakeLists.txt
├── sdkconfig.defaults          # committed
├── sdkconfig                   # NOT committed
├── partitions.csv
├── dependencies.lock           # committed, pins component versions
├── main/
│   ├── CMakeLists.txt
│   ├── idf_component.yml       # BSP dependency
│   └── main.c
├── components/                 # own drivers and modules
├── docs/
│   └── KNOWLEDGE_BASE.md       # this file
└── .gitignore
```

`.gitignore`:

```
build/
managed_components/
sdkconfig
sdkconfig.old
.vscode/
*.pyc
```

`main/idf_component.yml`:

```yaml
dependencies:
  idf: ">=5.5,<6.0"
  waveshare/esp32_s3_touch_amoled_1_75c: "^3.0.0"
```

### 5.1 `sdkconfig.defaults` starting point

All [A] as first written. 2026-12-07: `apps/_template/sdkconfig.defaults` takes the board's lines from the Muse SDK's profile for it instead (32 MB QIO 80 MHz flash, octal PSRAM at 80 MHz, the caches), with the table at 0x10000 [V]: it builds on v6.0.3; on the board, untested.

```
CONFIG_IDF_TARGET="esp32s3"
CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ_240=y

# 8 MB octal PSRAM inside the S3R8
CONFIG_SPIRAM=y
CONFIG_SPIRAM_MODE_OCT=y
CONFIG_SPIRAM_SPEED_80M=y

# 32 MB flash
CONFIG_ESPTOOLPY_FLASHSIZE_32MB=y

# logs over native USB
CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG=y

CONFIG_PARTITION_TABLE_CUSTOM=y
CONFIG_PARTITION_TABLE_CUSTOM_FILENAME="partitions.csv"
```

**Risk: 32 MB flash.** Flash above 16 MB needs 32-bit addressing. Support for that on quad flash with the ESP32-S3 has been restricted in ESP-IDF [A]. Copy whatever the vendor example does. If it is troublesome, configure 16 MB and leave the upper half unused until it is needed.

---

## 6. Language guidance

- **C** for anything touching ESP-IDF APIs, LVGL or the BSP. Matches every upstream example, so snippets paste in unchanged.
- **C++** is fine for application logic (state machines, UI screens). Keep exceptions and RTTI off unless needed; wrap C headers in `extern "C"`.
- **MicroPython / CircuitPython**: no board port found. Not researched further.
- **Rust**: see rejected options in section 1. Revisit if a community BSP for this board appears.

---

## 7. Known gotchas

| Issue | Detail | Status |
|---|---|---|
| Column offset | Visible area starts at column 6. A custom panel driver must call `esp_lcd_panel_set_gap(panel, 6, 0)` or the image is shifted and wraps. The BSP's init table handles this. | [S] |
| Byte order | The BSP declares `BSP_LCD_BIGENDIAN 0`, but one third-party author found the panel reads big-endian (wrong colours otherwise). Test with pure red, green and blue fills. | [S] |
| Round panel | 466 × 466 framebuffer, circular glass. Corners are not visible; keep UI inside the inscribed circle. | [V] |
| Framebuffer size | Full frame at RGB565 is 466 × 466 × 2 ≈ 434 KB. That does not fit comfortably in internal SRAM; allocate LVGL buffers from PSRAM or use partial buffers. | [A] |
| Shared I2C bus | Touch, PMIC, IMU and both codecs likely share one bus. Initialise it once and guard access. | [S] |
| AXP2101 rails | The PMIC powers the peripherals. Display or audio may stay dark until the correct rails are enabled. The BSP should do this; a custom init must too. | [A] |
| Unused power outputs | The other way round (2026-12-13): a fresh board has every AXP2101 output on and the BSP leaves them on, though only DCDC1 and ALDO1 feed anything (Muse's board file, from the schematic). Switch the rest off at every start: `lab_pmu_keep_rails()`. With them off, display, touch controller, speaker codec, flash and USB all work. ALDO1 stays on even without audio: whether the shared I2C bus works with the codecs unpowered is untested [A]. What the extra outputs cost in battery isn't measured [A]. | [V] sleepcast, board 2 |
| AMOLED burn-in | Avoid static full-brightness content; dim or sleep the panel when idle. | [A] |
| Touch INT in CST9217 modes | A dark screen that a tap should wake needs the CST9217 in its normal mode. Its "low power" command (0xD1 0x0F, from the cst92xx Rust driver and SensorLib's `REG_LOW_POWER_MODE`, both unverified there) holds INT low for good: read as an endless tap. Deep sleep (0xD1 0x05, as Muse uses) answers only its reset line (GPIO 2). In normal mode it likely drops to a slow scan when untouched: SensorLib names a command to disable that (0xD106) [A]. | [V] sleepcast, 2026-12-09 (INT low 48 of 50 samples after 0xD10F, 0 of 50 after the panel's SLPIN) |
| Panel sleep | CO5300 SLPIN (0x10) and SLPOUT (0x11) over the QSPI command path, 120 ms each before the next command, as Muse does; the touch line stays quiet. The BSP keeps the panel IO handle to itself: start the display with `bsp_display_new()` and `bsp_touch_new()` to have it. | [V] sleepcast, 2026-12-09 |
| Codecs at rest | Both stay powered on ALDO1, and the PMU keeps that rail (and their registers) across resets. ES7210 (mics, 7-bit 0x40): `es7210_stop()`'s sequence ends with 0x06 = 0x07, power down; reads back 07. ES8311 (speaker): `es8311_codec_new()` leaves it half on until the first close; its suspend sequence ends with 0x0D = 0xFC. | [V] sleepcast, 2026-12-09 |
| USB while light-sleeping | A board in automatic light sleep didn't show up on the Mac's USB when plugged in; once its serial port appeared after a tap woke it (2026-12-11), once not even then, until the cable was replugged (2026-12-12). The USB Serial/JTAG doesn't answer from light sleep, and the host may give up. sleepcast's fix: look for VBUS (the AXP2101's status, every 10 s), stay out of light sleep while it's there, and detach and attach (the PHY's D+ pull-up off 200 ms) if no host has taken the port. | [V] sleepcast, 2026-12-11 and 12 |
| Standby drain | sleepcast idle and dark on battery: about 4.2 %/h with the panel only dimmed and the codecs as left, about 0.4 %/h with the panel asleep (SLPIN) and both codecs powered down; the CPU in light sleep either way. | [V] sleepcast, 2026-12-10 and 11 |
| BSP weight | The BSP drags in LVGL, codecs and filesystems. For a minimal image, lift only the panel init from it (Apache-2.0 per the third-party report). | [S] |

---

## 8. Bring-up checklist

- [ ] Flash the vendor factory image or a stock example; confirm display, touch and audio work
- [ ] Download the schematic and fill in section 2.3
- [ ] Resolve the RTC and TF questions in section 2.2
- [ ] I2C scan; record addresses
- [ ] Flash the Muse prebuilt firmware with the Muse Gadget Web Flasher, pair it in the Muse app (Developer mode), confirm push-to-talk and captions
- [ ] Build the Muse SDK from source for `s3` (the 1.75C profile) on ESP-IDF v6.0.3
- [ ] Colour test: red, green, blue, white fills
- [ ] Touch coordinates match display orientation
- [ ] Speaker tone, then mic loopback
- [ ] Battery voltage and charge state readable from AXP2101
- [ ] Wi-Fi connects while the display is refreshing
- [ ] Measure idle and sleep current on battery
- [ ] Record the activation command in section 4.1

---

## 9. References

Vendor
- Product page: https://www.waveshare.com/esp32-s3-touch-amoled-1.75c.htm
- Wiki: https://docs.waveshare.com/ESP32-S3-Touch-AMOLED-1.75C
- Resources index: https://docs.waveshare.com/ESP32-S3-Touch-AMOLED-1.75C/Resources-And-Documents
- Examples repo: https://github.com/waveshareteam/ESP32-S3-Touch-AMOLED-1.75C
- Schematic: https://github.com/waveshareteam/ESP32-S3-Touch-AMOLED-1.75C/raw/main/hardware/schematic/ESP32-S3-Touch-AMOLED-1.75C-schematic.pdf
- BSP (registry): https://components.espressif.com/components/waveshare/esp32_s3_touch_amoled_1_75c
- BSP (source): https://github.com/waveshareteam/Waveshare-ESP32-components

Datasheets
- ESP32-S3: https://documentation.espressif.com/esp32-s3_datasheet_en.pdf
- ESP32-S3 TRM: https://documentation.espressif.com/esp32-s3_technical_reference_manual_en.pdf
- QMI8658: https://files.waveshare.com/wiki/common/QMI8658C.pdf
- AXP2101: https://files.waveshare.com/wiki/common/X-power-AXP2101_SWcharge_V1.0.pdf
- ES8311: https://files.waveshare.com/wiki/common/ES8311.DS.pdf
- CO5300, CST9217, ES7210: not linked by Waveshare; source separately

Espressif
- macOS setup: https://docs.espressif.com/projects/esp-idf/en/latest/esp32s3/get-started/macos-setup.html
- esp-hal (Rust): https://docs.rs/crate/esp-hal/latest

Muse gadgets (Meta)
- Site: https://gadgets.muse.ai
- SDK terms: https://gadgets.muse.ai/sdk-terms
- SDK repo: https://github.com/facebookincubator/muse-gadget-sdk (read at commit `440e06f`, 2026-11-27, `esp32/version.txt` 1.0.0)
- Web flasher: https://facebookincubator.github.io/muse-gadget-sdk/

Third party
- a3d example on this board (gap, byte order, IDF v5.5.4): https://components.espressif.com/components/0015/a3d/versions/0.9.3/examples/ESP-IDF/Waveshare_ESP32-S3-Touch-AMOLED-1.75C
- ESPHome config for the non-C 1.75 (sibling pins): https://devices.esphome.io/devices/waveshare-esp32-s3-touch-amoled-1.75
