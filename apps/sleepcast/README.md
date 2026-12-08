# sleepcast

A bedside story player for a 5-year-old, on the Waveshare ESP32-S3-Touch-AMOLED-1.75C. When she wakes in the night, she presses the bottom button (BOOT) and one children's sleep story plays, quietly and in the dark, then stops. A second press stops it early. No parent, no phone, no screen glow.

- Requirements, decisions, milestones: [`DESIGN.md`](DESIGN.md)
- The lab and its other apps: [`../../README.md`](../../README.md)

## Status

S0, the scaffold: the app builds and boots to a black screen; the state machine and its host tests are in. Buttons, the glyph and sound come in S1, stories in flash in S2 and S3 (DESIGN.md, milestones).

## Commands

```sh
tools/lab sleepcast build
tools/lab sleepcast test      # host tests (the state machine) under ASan and UBSan
tools/lab sleepcast flash     # replaces whatever app is on the board (Muse too): ask first
tools/lab sleepcast monitor
```

`tools/lab sleepcast flash` writes the bootloader, the partition table and the app; never NVS or the `stories` partition. Stories will get their own command (`tools/lab sleepcast stories <dir>`, S3).

## Stories

DRM-free audio the parent supplies: own recordings, public-domain audiobooks, bought downloads. **Never commit story audio**: `stories/` and `*.mp3`, `*.wav`, `*.aiff` under this app are ignored. For tests, make speech with macOS `say -o story.aiff "…"`.

## Options (`main/Kconfig.projbuild`)

| Option | Default | What |
|---|---|---|
| `CONFIG_SC_TAP_TO_PLAY` | y | a tap on the screen while idle starts a story too (owner to confirm) |
| `CONFIG_SC_VOLUME_CEILING` | 40 | the loudest a story may play, in percent, until the parent sets it |
| `CONFIG_SC_FADE_IN_MS` / `CONFIG_SC_FADE_OUT_MS` | 2000 / 3000 | fades in and out |
| `CONFIG_SC_GLYPH_MS` | 5000 | how long the dim glyph shows after a press |

Set them in `sdkconfig.defaults` to keep them.
