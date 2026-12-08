# sleepcast

A bedside story player for a 5-year-old, on the Waveshare ESP32-S3-Touch-AMOLED-1.75C. When she wakes in the night, she presses the bottom button (BOOT) and one children's sleep story plays, quietly and in the dark, then stops. A second press stops it early. No parent, no phone, no screen glow.

- Requirements, decisions, milestones: [`DESIGN.md`](DESIGN.md)
- The lab and its other apps: [`../../README.md`](../../README.md)

## Status

S0 to S2: the app boots to a black screen; BOOT starts a 2 s test tone (the stand-in for a story) and a pixel-art moon that fills the screen and glows slowly in dim amber for a minute; a second press stops it; flash above 16 MB is tested. To see the moon on the computer: `tools/lab sleepcast test`, then `build/sleepcast-tests/moon_test moon.ppm`. Stories come in S3 (DESIGN.md, milestones).

## Commands

```sh
tools/lab sleepcast build
tools/lab sleepcast test      # host tests (the state machine) under ASan and UBSan
tools/lab sleepcast flash     # over sleepcast: keeps the stories; from another app: --wipe (ask first)
tools/lab sleepcast monitor
```

sleepcast owns the whole flash (docs/FLASH_MAP.md): table at 0x8000, `nvs` at 0x9000, the app at 0x10000, `stories` from 0x410000 to the 32 MB end (28 MB, about 2 hours at 32 kbps). `tools/lab sleepcast flash` writes the bootloader, the table and the app, never `nvs` or `stories`; switching the board from another app to sleepcast erases everything first (`--wipe`), so nothing of Muse stays. Stories will get their own command (`tools/lab sleepcast stories <dir>`, S3).

The console (USB serial, 115200) takes bring-up commands for now: `>status`, `>tone` (as a press), `>flashtest` (S2's test; erases and rewrites four sectors of `stories`), `>power` (die temperature, USB, battery, charger), `>pm` (the clock and time at each power mode since boot), `>cpu` (each task's share since boot).

Power: idle and dark, the CPU runs at 20 MHz and light-sleeps (not while a computer is on USB: the console keeps it awake); a button or a touch wakes it.

## Stories

DRM-free audio the parent supplies: own recordings, public-domain audiobooks, bought downloads. **Never commit story audio**: `stories/` and `*.mp3`, `*.wav`, `*.aiff` under this app are ignored. For tests, make speech with macOS `say -o story.aiff "…"`.

## Options (`main/Kconfig.projbuild`)

| Option | Default | What |
|---|---|---|
| `CONFIG_SC_TAP_TO_PLAY` | y | a tap on the screen while idle starts a story too (owner to confirm) |
| `CONFIG_SC_VOLUME_CEILING` | 40 | the loudest a story may play, in percent, until the parent sets it |
| `CONFIG_SC_FADE_IN_MS` / `CONFIG_SC_FADE_OUT_MS` | 2000 / 3000 | fades in and out |
| `CONFIG_SC_GLYPH_MS` | 60000 | how long the moon glows after a press or a touch (the owner's minute) |
| `CONFIG_SC_GLOW_MIN` / `CONFIG_SC_GLOW_MAX` | 4 / 14 | the moon's slow glow, as panel brightness in percent |
| `CONFIG_SC_GLOW_PERIOD_MS` / `CONFIG_SC_GLOW_FADE_MS` | 4000 / 700 | one breath of the glow; its fades in and out |
| `CONFIG_SC_CPU_MIN_MHZ` | 20 | the CPU clock when idle (40 MHz crystal ÷ a whole number: 40, 20, 13, 10); 240 while the glyph shows or audio plays |

Set them in `sdkconfig.defaults` to keep them.
