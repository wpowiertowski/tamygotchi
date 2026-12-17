# sleepcast

A bedside story player for a 5-year-old, on the Waveshare ESP32-S3-Touch-AMOLED-1.75C. When she wakes in the night, she presses the bottom button (BOOT), or taps the screen, and one children's sleep story, picked at random, plays quietly in the dark, then stops. The top button (PWR) stops it early. No parent, no phone, no screen glow.

- Requirements, decisions, milestones: [`DESIGN.md`](DESIGN.md)
- The lab and its other apps: [`../../README.md`](../../README.md)

## Status

S0 to S4: the app boots to a black screen. BOOT or a tap plays a story at random, without repeats until every story has played (the round survives a power cut; new stories start a new one), fading in, with a pixel-art moon that fills the screen and glows slowly in dim amber while the story plays, and at least a minute; while it plays, BOOT or a tap only brings the moon back. PWR fades it out, and the moon dims to dark with it; then the board sleeps. While a story plays, a thin dark-orange ring round the edge of the screen, the stars' colour, shows the battery, a tenth of the circle for every 10 %. With no stories on the board, BOOT only shows the moon: stories are the only sound it makes. To see the moon on the computer: `tools/lab sleepcast test`, then `build/sleepcast-tests/moon_test moon.ppm`. Next, S5: the owner listens and tunes the volume (DESIGN.md, milestones).

## Commands

```sh
tools/lab sleepcast build
tools/lab sleepcast test      # host tests (the state machine) under ASan and UBSan
tools/lab sleepcast flash     # over sleepcast: keeps the stories; from another app: --wipe (ask first)
tools/lab sleepcast flash --no-touch     # the same, touch off: only BOOT plays (see below)
tools/lab sleepcast stories ~/Stories    # re-encode a folder of audio and write it to the board
tools/lab sleepcast monitor
```

**Touch on or off.** `--no-touch` with `build`, `flash`, `monitor`, `size` or `clean` is the touch-off build: taps do nothing, only BOOT plays a story and brings the moon, and the touch controller sleeps from boot. It builds in `build/sleepcast-no-touch/`, apart from the usual one; flashing either over the other keeps the stories. The board says which it runs at boot (`touch on` or `touch off`) and in `>status` (`touch=`).

**USB.** Light sleep switches the board's USB port off, and nothing wakes it when a cable goes in. So after plugging it in while it's dark, **press PWR once**: idle, PWR does nothing you see or hear, but the board wakes, finds USB power and stays awake while it's there (re-presenting itself to the computer if it isn't picked up), and the computer sees it within about 2 s. A press of BOOT, or a story ending, does the same. `>status` shows `usb=1`.

sleepcast owns the whole flash (docs/FLASH_MAP.md): table at 0x8000, `nvs` at 0x9000, the app at 0x10000, `stories` from 0x410000 to the 32 MB end (28 MB, about 2 hours at 32 kbps). `tools/lab sleepcast flash` writes the bootloader, the table and the app, never `nvs` or `stories`; switching the board from another app to sleepcast erases everything first (`--wipe`), so nothing of Muse stays. Stories have their own command, below.

The console (USB serial, 115200): `>play` (as BOOT), `>stop` (as PWR), `>list` (the stories; `*` marks those played this round), `>status`, and bring-up's `>flashtest` (S2's test; erases and rewrites four sectors of `stories`, so it's refused while stories are on the board), `>power` (die temperature, USB, battery, charger), `>pm` (the clock and time at each power mode since boot), `>cpu` (each task's share since boot).

PWR is also the power chip's key: the firmware sets it so that only a 10 s hold switches the board off.

Power: the CPU never runs above 80 MHz (a story plays at 80). Idle and dark, it runs at 20 MHz and light-sleeps (not while a computer is on USB: the console keeps it awake); a button or a touch wakes it.

## Stories

DRM-free audio the parent supplies: own recordings, public-domain audiobooks, bought downloads. **Never commit story audio**: `stories/` and `*.mp3`, `*.wav`, `*.aiff` under this app are ignored. For tests, make speech with macOS `say -o story.aiff "…"`.

Put the stories in a folder (anywhere; 4 to 6 is the plan, up to 16), with the board on USB and sleepcast on it:

```sh
tools/lab sleepcast stories ~/Stories            # [port] when there's more than one
tools/lab sleepcast stories ~/Stories --pack-only   # just encode, into build/sleepcast-pack/
```

Any format ffmpeg reads (MP3, M4A/AAC, WAV, FLAC, Ogg, AIFF; video files give their sound) becomes the one the board plays best: MP3, mono, 24 kHz, 32 kbps constant bitrate, every story at the same loudness (−16 LUFS), with no tags. About 2 hours fit at 32 kbps; if they don't, the packer drops to 24 then 16 kbps and says so. The title is the file name with a leading number taken off (`01 - The sleepy owl.m4a` → "The sleepy owl"). Each run replaces all the stories on the board; flashing the firmware keeps them. Needs `brew install ffmpeg`, and `tools/lab setup` for littlefs-python.

## Options (`main/Kconfig.projbuild`)

| Option | Default | What |
|---|---|---|
| `CONFIG_SC_TOUCH` | y | the touch screen; off (`--no-touch`), only BOOT plays and the touch controller sleeps |
| `CONFIG_SC_TAP_TO_PLAY` | y | a tap on the screen while idle starts a story too (owner: yes); off, a tap only shows the moon |
| `CONFIG_SC_USB_CHECK_MS` | 10000 | how often it looks for USB power while awake or on USB; asleep on battery it doesn't (PWR after plugging in) |
| `CONFIG_SC_VOLUME_CEILING` | 46 | the loudest a story may play, in percent (0.5 dB a point), until the parent sets it; 40 until the owner's +15 % |
| `CONFIG_SC_FADE_IN_MS` / `CONFIG_SC_FADE_OUT_MS` | 2000 / 3000 | fades in and out |
| `CONFIG_SC_BATTERY_RING` | y | while a story plays, a dark-orange ring at the screen's edge shows the battery: 36° for every 10 %, rounded up |
| `CONFIG_SC_GLYPH_MS` | 60000 | how long the moon glows after BOOT or a touch (the owner's minute), at least: it glows the whole time a story plays |
| `CONFIG_SC_GLOW_MIN` / `CONFIG_SC_GLOW_MAX` | 4 / 14 | the moon's slow glow, as panel brightness in percent |
| `CONFIG_SC_GLOW_PERIOD_MS` / `CONFIG_SC_GLOW_FADE_MS` | 4000 / 700 | one breath of the glow; its fades in and out |
| `CONFIG_SC_CPU_MIN_MHZ` | 20 | the CPU clock between bits of work and when idle (40 MHz crystal ÷ a whole number: 40, 20, 13, 10) |
| `CONFIG_SC_CPU_MAX_MHZ` | 80 | the clock while a task runs, and all through a story (the audio driver's floor); 80 is enough: decoding takes about 11 % of real time, the moon draws in 54 ms |

Set them in `sdkconfig.defaults` to keep them.
