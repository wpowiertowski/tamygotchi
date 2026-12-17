# sleepcast: design

A bedside story player on the Waveshare ESP32-S3-Touch-AMOLED-1.75C for the owner's 5-year-old daughter. She sometimes wakes in the night and can't get back to sleep; a children's sleep story helps, and today a parent has to come and play one from a phone app. With sleepcast she starts one story herself, in the dark, with no parent and no screen glow. It plays once and stops.

Status tags as in `docs/KNOWLEDGE_BASE.md`: [V] verified against a primary source, [S] secondary or sibling board, [A] assumption.

Status (2026-12-07): S0 to S4 done; S5 (the owner listens; volume) next.

## Requirements (v1)

| # | Requirement |
|---|---|
| R1 | One action starts a story: a press of the bottom button (BOOT). A second press stops it. Tapping the screen while idle also starts a story; owner to confirm; a build option (`CONFIG_SC_TAP_TO_PLAY`, default y). **Changed 2026-12-07 (owner):** BOOT or a tap wakes and plays; the top button (PWR) stops. While a story plays, BOOT or a tap only brings the moon back |
| R2 | Exactly one story per start, then silence and a dark screen. No chaining |
| R3 | Each start plays the next story in the parent's playlist, wrapping round. The position survives power loss. **Changed 2026-12-07 (owner):** each start plays a story at random, never the one played last (when there's more than one). Nothing to persist. **Changed 2026-12-08 (owner):** random without repeats until every story has played (a shuffle bag); the round survives power loss |
| R4 | Quiet by design: a parent-set volume ceiling enforced in firmware; fade in over about 2 s, fade out over about 3 s on stop and at the end; no pop when the amp switches |
| R5 | Dark by design: black screen; after a press, one dim warm (amber or red) glyph for about 5 s, then the panel off while playing. No white or blue anywhere. Move the glyph a few pixels each time against burn-in |
| R6 | Offline: stories live on the device. No Wi-Fi or Bluetooth is started in v1 |
| R7 | Parent controls over the USB serial console in v1: list stories, set the next one, set the volume ceiling, play, stop, status. (With R3 random, "set the next one" goes; the volume ceiling is still to come, S5) |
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
| PWR button | GPIO 3, high while held (through a BSS138). It's also the PMU's power key: held long, the PMU cuts power, so PWR isn't the play button. The stop button since 2026-12-07; `sc_board` sets the hold to switch off to its longest, 10 s (AXP2101 0x27 bits 3:2 = 11, as Muse does): the board read `1c`, already 10 s | [V] driver; [V] register read at boot |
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
| **Buttons, 2026-12-07** (owner: "use one of the two buttons as the stop button and the other button along with the screen tap can be wake + play") | BOOT (bottom) and a tap: wake and play a story when idle; while one plays or fades, only the moon. PWR (top): stop, a 3 s fade; nothing when idle. The state machine's press became two events, `play` and `stop` | BOOT is the easy one to find in the dark; PWR is the PMU's power key, so it only ever stops, and switching off needs a 10 s hold |
| **Random stories, 2026-12-07** (owner: "pick one at random when the device is woken up from idle") | `sc_store_pick()`: `esp_random()` over the stories, skipping the one picked last when there's more than one. Replaces R3's playlist; no position in NVS | The owner's call. With 4 to 6 stories, no story twice in a row |
| **Louder, 2026-12-08** (owner, after listening to a story: "raise the volume by 15%") | `CONFIG_SC_VOLUME_CEILING` 40 → 46. The codec's scale is linear in dB, 0.5 dB a point (`esp_codec_dev`'s default curve, −50 to 0 dB [V]), so 40 was −30 dB and 46 is −27 dB: +3 dB | 15 % of the setting. (15 % more amplitude would have been +1.2 dB, about 42.) The owner judges it by ear |
| **The moon glows while a story plays, 2026-12-08** (owner: "keep the moon glow animation for as long as a story is playing") | The glyph goes off only when the state machine is back in IDLE *and* `CONFIG_SC_GLYPH_MS` has passed since the last play or tap: a story keeps it on however long it runs; at its end it fades with the story (its minute long over). With no story (a tap without tap-to-play), the minute as before | The owner's call. A static image for a 12 to 15 minute story, at 4 to 14 % brightness in warm colours, still moving up to 8 px at each play against burn-in; whether it needs a slow drift while it glows is an open question [A]. The CPU is at full speed while a story plays anyway |
| **Stop puts the moon out, 2026-12-08** (owner: "when the stop button is pressed lets also dim the moon until dark as the music stops and then put the device to sleep") | PWR (stop), whenever the moon is on, ends its glow at once (whatever is left of the minute): a new action, `SC_ACT_DIM_OUT`, dims it to dark over `CONFIG_SC_FADE_OUT_MS` (3 s), the same as the audio's fade. Then the main loop is idle and dark and sleeps (light sleep off USB). PWR with only the moon glowing dims it too. BOOT or a tap during the fade brings the moon back (and its minute). Verified on the board: `stop: playing -> fade_out +fade +dim`, idle 3 s later with no panel-off after [V] | PWR means "goodnight": sound and light go together |
| **80 MHz at most, 2026-12-08** (owner: "is the 240 MHz necessary when playing audio and displaying the glow? … run at lowest necessary frequency") | `CONFIG_SC_CPU_MAX_MHZ` = 80, the `esp_pm` maximum; the 240 MHz lock is gone. A story holds an `APB_FREQ_MAX` lock (80 MHz, no light sleep) from asking for it to its end; otherwise the CPU drops to 20 MHz between bits of work and light-sleeps when idle and dark | Two findings [V]: ESP-IDF runs the CPU at the *maximum* whenever any task runs (its `rtos0`/`rtos1` `CPU_FREQ_MAX` locks), so the maximum, not our lock, set the clock for every bit of work, the glow's 10 ms poll included; and the I2S driver holds `APB_FREQ_MAX` while audio runs, which on the S3 needs 80 MHz, so nothing lower can play. Measured at 80: the MP3 decoder at 10.8 to 16 % of real time, the clock at 80 the whole story, the moon drawn in 54 ms (at 240 it was no quicker to see). Boot takes about a second longer |
| **Low power while dark, 2026-12-09** (owner, after an idle battery test, 98 % to 19 % in 19 h at 97 % light sleep: "permanently disable microphone for sleepcast, also disable screen and speaker chips while the board goes into low power state and enter low power mode for the touch controller") | **Mics:** the ES7210 is powered down at every boot (`sc_board`, `es7210_stop()`'s sequence; reads back 0x06 = 07) and never started. **Speaker:** the ES8311 is suspended at boot (its driver's suspend sequence; 0x0D = FC), as each story's close already left it; the amp pin is low. **Screen:** while dark the CO5300 sleeps (SLPIN), and wakes (SLPOUT, 120 ms) before the moon is drawn; `sc_ui` starts the display itself (`bsp_display_new`, `bsp_touch_new`), as `bsp_display_start()` does, to have the panel's IO handle. **Touch:** left in its normal mode | The board was asleep 97 % of the night yet used about 4 % an hour: the parts around it, not the CPU. Touch: the CST9217's "low power" command (0xD1 0x0F) holds its INT line low (48 of 50 samples), which the board took as endless taps and played story after story; deep sleep (0xD1 0x05) answers only its reset line, so no tap could wake the screen. Normal mode likely scans slowly by itself when untouched [A]. The moon now shows about 120 ms later (the panel's wake). The effect on the battery is the next overnight test |
| **Battery ring, 2026-12-17** (owner: "a simple battery indicator displaying while the story plays in a form of a yellow ring around the outer edge of the screen, coarse reading 36 degrees for every 10 % of battery") | While a story plays (from its start to its fade), an LVGL arc 4 px wide (8 at first; owner, the same day: thinner) at the edge of the screen, the stars' dark orange (`SC_MOON_PALETTE[SC_MOON_STAR]`, `0x6a3c00`; yellow `0xF0B400` at first, then the owner: darker, to match the moon), from 12 o'clock clockwise: 36° for every 10 % (`sc_ring.h`, host-tested), rounded up so 1 to 10 % shows one segment and only 0 % none. Read from the PMU's fuel gauge (0xA4) as the story starts and every minute while it plays; hidden if the PMU doesn't answer. It glows and fades with the moon (the panel's brightness) and doesn't drift. `CONFIG_SC_BATTERY_RING` | The owner's design. Rounded up so a battery about to run out doesn't look already empty. On the board: `battery 7%: ring 1 of 10` as a story started [V]; the owner approved the look on the board, 4 px in the stars' orange [V] |
| **No timed USB check on battery, 2026-12-17** (owner: "can we do something about the 10s usb check and eliminate it") | Asleep on battery the board no longer wakes every 10 s: it waits with no timeout, as before 2026-12-12. It looks for USB power on every wake from idle instead (a button, the player, the console), and every 10 s while awake or on USB (to notice the cable go). After plugging in while dark: press PWR once (silent when idle) | ESP-IDF switches the USB Serial/JTAG pad off on every light sleep (`sleep_console_usj_pad_backup_and_disable()`, `esp_hw_support/sleep_modes.c`) [V], and the PMU's IRQ isn't wired to the ESP32, so no wake source says a cable came: checking by time was the only way without a press. The owner's second board ran down in about three days ([`Standby drain`](#open-questions)); the 10 s wakes cost a few ms each, likely not the main cause [A], but cost something |
| **Only the power outputs it needs, 2026-12-13** (owner: "disable any unused power outputs and build that into the sleepcast fw … also apply the learning to future apps or the template, only necessary outputs should be on") | `sc_board` calls `lab_pmu_keep_rails()` at every boot (`components/lab_pmu`, shared with the template): DCDC1 (the ESP32) and ALDO1 (the codecs) stay on, the AXP2101's other outputs go off and are read back | Until now sleepcast only read them, and the first board had them off because Muse had done it; a full power loss would have undone that. The second board, fresh from the factory, had them all on: DCDC 0f → 01, LDO ff 01 → 01 00, the same after a restart, and a story and the moon play [V]. Not in the flashing script: the PMU is on I2C, out of esptool's reach. The 0.4 %/h standby was measured on the first board, with them off; the second's isn't measured |
| **Touch on or off, 2026-12-12** (owner: "a switch so that we can flash the board with either touch enabled or disabled; in the disabled mode only the boot button starts the story and moon glow … put the touch controller into low power or power down mode") | `CONFIG_SC_TOUCH` (default on). `tools/lab sleepcast build\|flash --no-touch` adds `sdkconfig.no-touch` to the defaults and builds in `build/sleepcast-no-touch/` (a variant hook in `tools/lib/idf_app.sh`). Off: no touch input for LVGL, the touch line no wake source, and the CST9217 in deep sleep (0xD1 0x05) from boot; only its reset line would wake it. The owner's board runs touch off from 2026-12-12 | Deep sleep is the controller's lowest mode, and with touch off nothing needs to wake it. On the board: INT low 0 of 20 samples after it; boot says `touch off (BOOT only)` [V] |
| **USB seen while asleep, 2026-12-12** (owner: "implement the usb fix … wake every 10 s") | Idle and dark, the main loop wakes every `CONFIG_SC_USB_CHECK_MS` (10 s) to read the PMU's VBUS. While USB power is there it holds a `NO_LIGHT_SLEEP` lock; if no computer has taken the port (no SOF) 2 s after it came, it detaches and attaches once (the USB PHY's D+ pull-up off for 200 ms). Without USB power: light sleep as before | The board was plugged in asleep and the Mac never saw it, even once a story woke it, until the cable was replugged [V]. The PMU's IRQ line isn't wired to the ESP32, so nothing would wake it on USB: hence the check. On USB the battery charges, so staying awake costs nothing; on battery the check is a few ms every 10 s |
| **No test audio, 2026-12-08** (owner: "remove from the board any other test audio like beeps or the test story") | The S1 test tone is gone from the firmware: with no stories, BOOT or a tap shows the moon and plays nothing (the state machine gets an error and goes back to idle). The `say` test stories were replaced by the owner's three (`tools/lab sleepcast stories` writes the whole story set; their 2 474-block image covers the test image's 82 blocks), and deleted from `build/` | Stories are the only sound the board makes |
| **A shuffle bag, 2026-12-08** (owner: "random without repeats until all stories played") | `sc_pick.c` (plain C, `tests/pick_test.c`): each round plays every story once in a random order; a new round never starts with the story that ended the last one (with two stories they simply alternate). A story counts as played when it's picked, even if stopped early. The round (a bit per story, the last one) is kept in NVS, namespace `sleepcast`, with a hash of the stories' files and lengths, so a power cut keeps the round and writing new stories starts a fresh one. NVS is opened by `sc_store`; if it won't open, the round lasts until a reboot (never erased) | Replaces 2026-12-07's "any but the last", which could play one story often and another rarely. Verified on the board: 4, 2, 3, a reset, 1, 5; the next round started 1, 4 [V] |
| **Stories on the device, 2026-12-07** | `tools/lab sleepcast stories DIR`: every audio file in DIR (anything ffmpeg reads) → MP3 mono 24 kHz CBR, 32 kbps (24, then 16 if they don't fit), `loudnorm` to **−16 LUFS**, −1.5 dBTP, no tags or Xing header → `stories.json` (file, title from the file name, length) → a LittleFS image (`littlefs-python` 0.19.2, LittleFS 2.11, as `joltwallet/littlefs` 1.23.4) only as many blocks as the stories need → written at 0x410000 by esptool, only onto a board that holds sleepcast. The device mounts it read-only (never formats it) and takes its size from the superblock [V]. The player decodes with `esp_audio_codec` 2.7's simple MP3 decoder; fades are software gain, the ceiling the codec's volume; "story end" goes out when 3 s are left by the manifest's length | −16 instead of −23 LUFS: speech at −23 would be about 7 dB quieter than the S1 tone the owner found "very quiet". A whole-partition image is 29 MB of mostly erased blocks to erase and write; five test stories make 82 blocks, written in 1.5 s [V]. Other decoders and all encoders are left out of the image (`sdkconfig.defaults`) |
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
│   ├── idf_component.yml   # BSP; esp_audio_codec, littlefs, cjson (S3)
│   ├── Kconfig.projbuild   # CONFIG_SC_* options
│   ├── main.c              # boot and wiring; runs the state machine
│   ├── sc_state.c/.h       # the state machine: plain C, host-tested       (S0)
│   ├── sc_board.c/.h       # BOOT/PWR debounce, amp enable, PMU rails      (S1)
│   ├── sc_ui.c/.h          # black screen, dim glyph, panel on and off     (S1)
│   ├── sc_player.c/.h      # file → decoder → gain and fade → codec        (S4)
│   ├── sc_store.c/.h       # LittleFS (read-only), stories.json, the round in NVS (S3)
│   ├── sc_pick.c/.h        # the shuffle bag: plain C, host-tested
│   └── sc_console.c/.h     # parent commands over USB serial               (S5)
├── tests/                  # host tests: the state machine, the moon, the shuffle bag
└── tools/pack_stories.py   # any audio → MP3 → stories.json → LittleFS image (S3)
```

## State machine

```
IDLE ──play (BOOT)/tap──► WAKE (moon on, the round's next story) ──started──► PLAYING
WAKE, PLAYING ──stop (PWR)──► FADE_OUT (3 s, the moon dimming with it) ──► IDLE (dark: sleep)
PLAYING ──3 s of story left──► FADE_OUT ──► IDLE
WAKE, PLAYING, FADE_OUT ──play/tap──► the moon again, nothing else
any ──error──► IDLE (log it; never loop on errors)
```

The moon glows `CONFIG_SC_GLYPH_MS` after the last play or tap, then the panel goes dark, story or not. (Until 2026-12-07 one "press" did both play and stop.)

## Console protocol (S5)

Lines like Muse's `>sdk_token=` handshake, so they're easy to send from a script: `>list`, `>status`, `>next=<n>`, `>vol_max=<0-100>`, `>play`, `>stop`, each answered with `@<cmd> ok` or `@<cmd> error <why>`.

Now (2026-12-07): `>play` (as BOOT), `>stop` (as PWR), `>list` (with `*` on those played this round, from 2026-12-08), `>status`, and bring-up's `>flashtest` (refused while stories are mounted: it erases sectors), `>power`, `>cpu`, `>pm`. S1's `>tone` went: with no stories on the board, play gave the tone (until 2026-12-08: the tone went too). `>vol_max=` is S5; `>next=` went with R3.

## Milestones

| # | Goal | Done when |
|---|---|---|
| S0 | Scaffold | `tools/lab new sleepcast`; `app.env`, `README.md` and this file filled from the brief; the partition table above; `sc_state` with host tests under ASan and UBSan in CI; builds locally and in CI. **Done** (2026-12-07): builds (0x95d80 bytes, 85% of the 4 MB `factory` free); `tools/lab sleepcast test` passes and catches injected bugs |
| S1 | Bring-up | On the board: black screen with the dim glyph; BOOT and PWR presses logged, debounced; a 2 s, 440 Hz tone generated in code plays at 24 kHz with the amp enabled, at low volume, with no pop at start or stop. If there's no sound, check ALDO1 is on and record the answer [V] in KB §2.3. **Done** (2026-12-07): boots to black; ALDO1 on [V]; taps logged and start the tone (a tap that wakes the dark screen is also seen by LVGL ~150 ms later, as a second tap the state machine ignores); PWR logged as a press and nothing more; the owner saw the moon ("looks good") and heard the tone, "very quiet but audible" [V]. The moon glows its minute and fades; the full-speed lock isn't held during the glow [V]. Off USB (no computer, so light sleep is allowed), it wakes correctly from the dark screen (owner) [V]. Pops: "if present, minimal" (owner) [V]. The tone then raised 20 % at the owner's request (level 0.2 to 0.24 of full scale, about -12 dBFS; the volume ceiling unchanged) |
| S2 | Flash above 16 MB | On the board: `esp_partition` erase, write, read back and verify a pattern in the first, a middle and the last sector of `stories`. Record the result [V] in FLASH_MAP and here, and pick storage or its fallback. **Done** (2026-12-07), twice: `stories` at 0x1000000 (first, middle, last sectors), then the new 0x410000 to 0x2000000 (first, first at 16 MB, middle at 0x1208000, last at 0x1FFF000); each erased, written, read back and erased, the sectors 16 MB below unchanged (no wrap) [V]. Storage: the whole rest of the flash (decisions) |
| S3 | Story store | `pack_stories.py` and `tools/lab sleepcast stories <dir>`; the device mounts LittleFS and lists the stories at boot. Test content made with macOS `say`, not copyrighted audio. **Done** (2026-12-07): five `say` stories (AIFF, M4A, WAV, CAF) packed at 32 kbps into 82 blocks, written in 1.5 s; listed at boot and by `>list`; kept across a firmware flash [V] |
| S4 | Playback | One story plays from flash start to finish, with fades and the volume ceiling; a press stops it. **Done** (2026-12-07), from the logs: a story plays to its end (story end 3 s before, then the fade and stop); PWR's `>stop` mid-story fades 3 s and stops; `>play` while playing only brings the moon; five picks in a row never repeated the last [V]. By ear: S5 |
| S5 | Night UX | R1 to R7 complete; ~~the playlist position persists~~ (random since 2026-12-07); the owner listens on the real speaker and approves the bitrate and loudness, and the volume ceiling (`>vol_max=`) |
| S6 | Switching and power | Flash Muse, then sleepcast, then Muse again (each switch with `--wipe`): sleepcast comes up with no Muse data, and Muse comes back after its token and pairing are sent again. Record both [V]. Measure idle current on battery. (Changed 2026-12-07: switching wipes, so Muse no longer keeps its token across a switch) |

## Open questions

| Item | Notes |
|---|---|
| Tap to play | On by default; owner to confirm (R1). Confirmed 2026-12-07: a tap wakes and plays |
| PMU defaults | After a full power-down (battery out, USB off), are DCDC1 and ALDO1 on at boot by the AXP2101's own defaults? `sc_board` switches ALDO1 on if not [A]. 2026-12-13: a board that never ran Muse had every output on, those two included [V]; `lab_pmu` now sets them at every boot, whatever they were |
| PWR hold time | How long a PWR hold takes the PMU to cut power: [S]. Set to 10 s at every boot (2026-12-07); the hold itself not timed on the board [A] |
| Bitrate and loudness | 32 kbps MP3 at −16 LUFS on this speaker: S5, by ear [A] |
| `littlefs-python`, `joltwallet/littlefs` versions | Pinned 2026-12-07: 0.19.2 (`requirements.txt`) and `^1.23` (1.23.4 in `dependencies.lock`), both LittleFS 2.11, on-disk 2.1; an image from one mounts in the other [V] |
| Volume ceiling default | 40% until tuned in S5 [A]; 46% from 2026-12-08 (owner, after listening: 15 % up) |
| Light sleep off USB | Wakes correctly from the dark screen [V] (owner, 2026-12-07). How much current it saves isn't measured: the board can't measure current (S6) [A] |
| Burn-in, the moon all story long | 12 to 15 minutes a night of the same image, dim and warm, moved at each play. A slow drift while it glows, if it ever shows [A] |
| The codecs while idle | The ES8311 is closed between plays; the ES7210 (mics, unused) stays as the last firmware left it, powered on ALDO1 [A]. 2026-12-09: both powered down from boot; ALDO1 itself stays on (both codecs share it) |
| Standby drain | 2026-12-09, before the low-power changes: 98 % to 19 % in 18 h 59 min idle on battery, light sleep 97 % of the time, about 4.2 % an hour [V]. After them, 2026-12-11: 100 % to 92 % in about 19 h 50 min idle on battery, about 0.4 % an hour, ten times less: roughly ten days from full to empty in standby [V] (read under charge, so a point or two optimistic). No reboot. The battery's capacity is unknown (KB §2.2), so no mA figure |
