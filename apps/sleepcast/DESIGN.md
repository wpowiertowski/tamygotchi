# sleepcast: design

A bedside story player on the Waveshare ESP32-S3-Touch-AMOLED-1.75C for the owner's 5-year-old daughter. She sometimes wakes in the night and can't get back to sleep; a children's sleep story helps, and today a parent has to come and play one from a phone app. With sleepcast she starts one story herself, in the dark, with no parent and no screen glow. It plays once and stops.

Status tags as in `docs/KNOWLEDGE_BASE.md`: [V] verified against a primary source, [S] secondary or sibling board, [A] assumption.

Status (2026-12-07): S0, S1 and S2 done; S3 (the story store) next, when the owner says.

## Requirements (v1)

| # | Requirement |
|---|---|
| R1 | One action starts a story: a press of the bottom button (BOOT). A second press stops it. Tapping the screen while idle also starts a story; owner to confirm; a build option (`CONFIG_SC_TAP_TO_PLAY`, default y) |
| R2 | Exactly one story per start, then silence and a dark screen. No chaining |
| R3 | Each start plays the next story in the parent's playlist, wrapping round. The position survives power loss |
| R4 | Quiet by design: a parent-set volume ceiling enforced in firmware; fade in over about 2 s, fade out over about 3 s on stop and at the end; no pop when the amp switches |
| R5 | Dark by design: black screen; after a press, one dim warm (amber or red) glyph for about 5 s, then the panel off while playing. No white or blue anywhere. Move the glyph a few pixels each time against burn-in |
| R6 | Offline: stories live on the device. No Wi-Fi or Bluetooth is started in v1 |
| R7 | Parent controls over the USB serial console in v1: list stories, set the next one, set the volume ceiling, play, stop, status |
| R8 | Lives on USB power at the bedside; battery is a bonus (measured in S6) |
| R9 | Content is DRM-free audio the parent supplies (own recordings, public-domain audiobooks, bought downloads). Never commit story audio to the repo |

## Hardware used

| Item | Fact | Status |
|---|---|---|
| Speaker path | ES8311 mono codec → amplifier → built-in speaker; amp enable on GPIO 46 (`BSP_POWER_AMP_IO`) | [V] BSP 3.0.0 header (KB §2.3) |
| ES8311 DAC | 24-bit, 8 to 96 kHz, 110 dB SNR, −80 dB THD+N | [V] Everest datasheet |
| I2S default | `bsp_audio_init(NULL)`: 16-bit mono duplex at 22050 Hz; pass your own `i2s_std_config_t` for another rate | [V] KB §2.3 |
| Codec power | Only DCDC1 (VCC3V3) and ALDO1 (A3V3, the codecs' rail) feed anything; the Muse driver turns the other rails off. Read at boot by `sc_board`: DCDC `01`, LDO `01`, so DCDC1 and ALDO1 on and nothing else; the PMU keeps those settings across flashes and wipes, until power is removed | [V] Muse board driver; [V] S1 |
| PMU | AXP2101; the BSP has no driver for it | [V] KB §2.3 |
| BOOT button | GPIO 0, active low | [V] Muse board driver |
| PWR button | GPIO 3, high while held (through a BSS138). It's also the PMU's power key: held long, the PMU cuts power, so PWR isn't the play button | [V] driver; hold time [S] |
| Buttons in BSP | `BSP_CAPS_BUTTONS 0`: read the GPIOs ourselves | [V] |
| microSD | None on the 1.75C | [S] comparison table |
| Flash | 32 MB, all of it this app's while it's on the board (docs/FLASH_MAP.md); above 16 MB reads and writes correctly | [V] S2 |
| Display | CO5300 466 × 466 round AMOLED: even-aligned update windows, visible area from column 6, check byte order | [V] / [S] KB §7 |
| Radio | 2.4 GHz Wi-Fi and Bluetooth LE only: no Classic Bluetooth, so no ordinary Bluetooth speakers | [V] |

## Decisions

2026-12-07, from brief 2; the owner may revise.

| Topic | Decision | Why |
|---|---|---|
| Base | A standalone ESP-IDF app made with `tools/lab new sleepcast`: IDF v6.0.3, Waveshare BSP `^3.0.0` | Same toolchain as Muse; the BSP is proven on v6.0.3 [V]. The Muse SDK is a chat client; a story player needs none of it |
| Format on the device | MP3, mono, 24 kHz, 32 kbps CBR, loudness-normalised by the packer | `espressif/esp_audio_codec`'s simple decoder takes MP3 streams [V]. Its Opus path takes raw Opus only, not Ogg [V], which would complicate packing. Whether 32 kbps sounds right for voice on this speaker is [A]: the owner listens in S5 |
| One I2S rate | 24 kHz fixed; the packer resamples everything | One I2S config, no reconfiguring per story |
| Decoder and output | `esp_audio_codec` (simple decoder) → software gain and fade → `esp_codec_dev` through `bsp_audio_codec_speaker_init()` | Official components [V]; software gain keeps the ceiling and fades independent of codec registers |
| Storage | LittleFS (`joltwallet/littlefs`, version [A]) in a `stories` partition at 0x1000000, the upper 16 MB, if S2 passes | Survives switching to Muse and back (FLASH_MAP rules 5 and 6). About 70 minutes at 32 kbps: 16 MiB × 8 ÷ 32 000 ≈ 4 190 s, a little less after filesystem overhead. **Superseded the same day, below** |
| Storage fallback | If S2 fails: `stories` from 0x420000 to 0x1000000 (about 52 minutes). This overlaps Muse's `ota_1` and every Muse partition after it, so the stories must be rewritten after Muse has run | Not needed: S2 passed |
| Packing | A host tool: `ffmpeg` transcode and `loudnorm` (start at −23 LUFS integrated, −2 dBTP; tune by ear) → `stories.json` → a LittleFS image with `littlefs-python` (PyPI, [A]) → written at the partition's offset by `tools/lab sleepcast stories <dir>` | Content stays out of the app image and the repo; an explicit data command (FLASH_MAP rule 6) |
| UI | LVGL through the BSP; black; one dim glyph | R5 |
| NVS | Namespace `sleepcast` only; never erase NVS | FLASH_MAP rule 2 |
| Board glue | Buttons, amp and PMU code in `main/sc_board.c` for now | `components/` only gets code when a second app needs it; this is the first candidate for `components/lab_board` |
| Default volume ceiling | `CONFIG_SC_VOLUME_CEILING=40` (percent) until the parent sets one | A guess [A]: tuned on the real speaker in S5 |
| **Owner, 2026-12-07: nothing of Muse on the board** | sleepcast is completely separate from Muse: when it's flashed, nothing Muse-related stays. Each lab app owns the whole flash; switching apps erases it (`flash --wipe`); Muse needs its token and pairing again afterwards | The owner's call; replaces the shared-NVS flash contract (docs/FLASH_MAP.md, history) |
| Layout, from that | ESP-IDF's usual places: table 0x8000, `nvs` 0x9000 (0x6000), `factory` 0x10000 (4 MB), `stories` 0x410000 to 0x2000000 (28 MB, LittleFS) | Nothing to line up with Muse any more. 28 MiB × 8 ÷ 32 000 ≈ 7 300 s: about 2 hours of stories, a little less after filesystem overhead |
| **The moon, 2026-12-07** (owner: "fill the screen, a slow glowing sprite, pixelated like the Muse sprites") | `sc_moon.c` draws a sleepy crescent (closed eye, warm cheek, craters, a dithered halo that hugs it, a few stars) on a 64 × 64 cell grid in the lab's sprite manner: palette ramps, 4 × 4 ordered dither, an outline pass. Scaled 7× to 448 × 448, centred on the round panel, drawn once into a PSRAM image. The glow is the panel's brightness: fade in, a slow breath between `CONFIG_SC_GLOW_MIN` and `_MAX` (4 and 14 %, period 4 s), fade out; no re-rendering. Every colour has no blue and none is white (`tests/moon_test.c` checks); it shifts up to 8 px each press against burn-in | Replaces R5's "one dim glyph" in size; keeps its rules (warm, dim, brief, moving). A brightness-only glow costs no CPU, so the board goes back to 20 MHz as soon as the fade ends |
| **The moon glows a minute, 2026-12-07** (owner: "make the moon glow for 1 min after touch") | `CONFIG_SC_GLYPH_MS` = 60000; each press or touch starts the minute again. The CPU is held at full speed only while the moon is drawn and while audio plays; for the rest of the glow it stays at 20 MHz | R5's "about 5 s" made longer by the owner. Still dim, warm and moving each time against burn-in; a minute at 4 to 14 % brightness |
| **Power, 2026-12-07** (owner: the board ran hot; "drop the frequency to 24 MHz") | `sc_power`: the CPU at 240 MHz only while the glyph shows or audio plays (a `CPU_FREQ_MAX` lock), otherwise `CONFIG_SC_CPU_MIN_MHZ` = **20 MHz** with automatic light sleep. LVGL's task and tick paused while dark. I2S output-only and enabled only while playing (the BSP's `bsp_audio_init()` left input and output running for good, holding a power lock). Buttons and the touch line wake it (level interrupts, one-shot, also light-sleep wake sources); the main loop sleeps on a task notification while idle and dark. The console keeps it out of light sleep while a computer is on USB (`CONFIG_USJ_NO_AUTO_LS_ON_CONNECTION`) | 24 MHz isn't a frequency the ESP32-S3 has: 240, 160 or 80 MHz from the PLL, or the 40 MHz crystal divided by a whole number (40, 20, 13, 10); 20 is the nearest. Before: LVGL rendered a black screen at about 12 % of a core and the CPU never slowed; idle die temperature 44 to 47 °C. After: 20 MHz 80 % of the time since boot, LVGL paused, I2S's lock held only during the tone; idle die temperature 31 °C [V] |
| State machine | `sc_state.c`: events in (press, tap, started, story end, error, tick), actions out (glyph, next story, play, fade out, stop, panel off); it touches no hardware. WAKE waits for the player to confirm the start; the player sends "story end" when a fade's length is left, so the end fades too; a press during a fade only shows the glyph; errors go to IDLE and nothing restarts | Host-testable (R2, R4, R5 timing); the hardware modules stay thin |

### Partition table

```
# Name,   Type, SubType,  Offset,    Size
nvs,      data, nvs,      0x9000,    0x6000,
factory,  app,  factory,  0x10000,   4M,
stories,  data, littlefs, 0x410000,  0x1BF0000,
```

No `otadata` or `phy_init` (no OTA, no radio). The brief's first table (table at 0x10000, `nvs` at Muse's 0x11000, `stories` at 0x1000000) was replaced on 2026-12-07 (decisions). With it, the bootloader booted `factory` while Muse's `otadata` was still at 0x1D000 [V] (S1, before the first wipe).

## Layout

```
apps/sleepcast/
├── app.env  app.sh  README.md  DESIGN.md
├── CMakeLists.txt  sdkconfig.defaults  partitions.csv  dependencies.lock
├── main/
│   ├── idf_component.yml   # BSP; esp_audio_codec, littlefs (from S3)
│   ├── Kconfig.projbuild   # CONFIG_SC_* options
│   ├── main.c              # boot and wiring; runs the state machine
│   ├── sc_state.c/.h       # the state machine: plain C, host-tested       (S0)
│   ├── sc_board.c/.h       # BOOT/PWR debounce, amp enable, PMU rails      (S1)
│   ├── sc_ui.c/.h          # black screen, dim glyph, panel on and off     (S1)
│   ├── sc_player.c/.h      # file → decoder → gain and fade → codec        (S4)
│   ├── sc_store.c/.h       # LittleFS, stories.json, position in NVS       (S3)
│   └── sc_console.c/.h     # parent commands over USB serial               (S5)
├── tests/                  # host tests: state machine now; manifest, rotation, fades later
└── tools/pack_stories.py   # (S3)
```

## State machine

```
IDLE ──press/tap──► WAKE (glyph on, pick next story) ──► PLAYING (panel off after ~5 s)
PLAYING ──press──► FADE_OUT (~3 s) ──► IDLE (dark)
PLAYING ──end of story──► FADE_OUT ──► IDLE
any ──error──► IDLE (log it; never loop on errors)
```

## Console protocol (S5)

Lines like Muse's `>sdk_token=` handshake, so they're easy to send from a script: `>list`, `>status`, `>next=<n>`, `>vol_max=<0-100>`, `>play`, `>stop`, each answered with `@<cmd> ok` or `@<cmd> error <why>`.

## Milestones

| # | Goal | Done when |
|---|---|---|
| S0 | Scaffold | `tools/lab new sleepcast`; `app.env`, `README.md` and this file filled from the brief; the partition table above; `sc_state` with host tests under ASan and UBSan in CI; builds locally and in CI. **Done** (2026-12-07): builds (0x95d80 bytes, 85% of the 4 MB `factory` free); `tools/lab sleepcast test` passes and catches injected bugs |
| S1 | Bring-up | On the board: black screen with the dim glyph; BOOT and PWR presses logged, debounced; a 2 s, 440 Hz tone generated in code plays at 24 kHz with the amp enabled, at low volume, with no pop at start or stop. If there's no sound, check ALDO1 is on and record the answer [V] in KB §2.3. **Done** (2026-12-07): boots to black; ALDO1 on [V]; taps logged and start the tone (a tap that wakes the dark screen is also seen by LVGL ~150 ms later, as a second tap the state machine ignores); PWR logged as a press and nothing more; the owner saw the moon ("looks good") and heard the tone, "very quiet but audible" [V]. The moon glows its minute and fades; the full-speed lock isn't held during the glow [V]. Off USB (no computer, so light sleep is allowed), it wakes correctly from the dark screen (owner) [V]. Pops: "if present, minimal" (owner) [V]. The tone then raised 20 % at the owner's request (level 0.2 to 0.24 of full scale, about -12 dBFS; the volume ceiling unchanged) |
| S2 | Flash above 16 MB | On the board: `esp_partition` erase, write, read back and verify a pattern in the first, a middle and the last sector of `stories`. Record the result [V] in FLASH_MAP and here, and pick storage or its fallback. **Done** (2026-12-07), twice: `stories` at 0x1000000 (first, middle, last sectors), then the new 0x410000 to 0x2000000 (first, first at 16 MB, middle at 0x1208000, last at 0x1FFF000); each erased, written, read back and erased, the sectors 16 MB below unchanged (no wrap) [V]. Storage: the whole rest of the flash (decisions) |
| S3 | Story store | `pack_stories.py` and `tools/lab sleepcast stories <dir>`; the device mounts LittleFS and lists the stories at boot. Test content made with macOS `say`, not copyrighted audio |
| S4 | Playback | One story plays from flash start to finish, with fades and the volume ceiling; a press stops it |
| S5 | Night UX | R1 to R7 complete; the playlist position persists; the owner listens on the real speaker and approves the bitrate and loudness |
| S6 | Switching and power | Flash Muse, then sleepcast, then Muse again (each switch with `--wipe`): sleepcast comes up with no Muse data, and Muse comes back after its token and pairing are sent again. Record both [V]. Measure idle current on battery. (Changed 2026-12-07: switching wipes, so Muse no longer keeps its token across a switch) |

## Open questions

| Item | Notes |
|---|---|
| Tap to play | On by default; owner to confirm (R1) |
| PMU defaults | After a full power-down (battery out, USB off), are DCDC1 and ALDO1 on at boot by the AXP2101's own defaults? `sc_board` switches ALDO1 on if not [A] |
| PWR hold time | How long a PWR hold takes the PMU to cut power: [S] |
| Bitrate and loudness | 32 kbps MP3 at −23 LUFS on this speaker: S5, by ear [A] |
| `littlefs-python`, `joltwallet/littlefs` versions | Pinned in S3 [A] |
| Volume ceiling default | 40% until tuned in S5 [A] |
| Light sleep off USB | Wakes correctly from the dark screen [V] (owner, 2026-12-07). How much current it saves isn't measured: the board can't measure current (S6) [A] |
| The codecs while idle | The ES8311 is closed between plays; the ES7210 (mics, unused) stays as the last firmware left it, powered on ALDO1 [A] |
