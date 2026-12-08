# Tamygotchi

Tamygotchi is a lab of single-purpose firmware apps for one board: the Waveshare ESP32-S3-Touch-AMOLED-1.75C. Each app is the only thing on the board while it's flashed: there's no launcher, and switching apps means flashing another one. Apps run on ESP-IDF with as little else as they need.

## The board

ESP32-S3R8 (8 MB octal PSRAM), 32 MB flash, a 1.75" 466 × 466 round AMOLED (CO5300) with touch, two mics and a speaker, a PMIC and battery, an IMU, native USB. Details, pins and gotchas: [`docs/KNOWLEDGE_BASE.md`](docs/KNOWLEDGE_BASE.md). How apps share the flash without wiping each other's data: [`docs/FLASH_MAP.md`](docs/FLASH_MAP.md).

## Apps

| App | Kind | Status | What |
|---|---|---|---|
| [`muse`](apps/muse/README.md) | muse-overlay | M4 done on the board | A Muse companion with push-to-talk and Tamy, its pixel character; an overlay on Meta's Muse Gadget SDK |
| [`sleepcast`](apps/sleepcast/README.md) | idf | S0: scaffold | A bedside story player for a 5-year-old: one press, one story, in the dark |
| [`_template`](apps/_template/README.md) | idf | builds | The smallest ESP-IDF app for the board; `tools/lab new` copies it |

How apps are laid out, and how to add one: [`apps/README.md`](apps/README.md).

## Quick start

```sh
tools/lab setup idf          # once: brew tools, .venv, ESP-IDF v6.0.3 in ~/Developer/esp, each app's setup
tools/lab list               # the apps
tools/lab muse build         # build an app
tools/lab muse flash         # flash it; switching from another app needs --wipe (erases the board)
tools/lab new myapp          # a new ESP-IDF app from apps/_template; then tools/lab myapp build
```

`tools/lab <app> help` lists an app's commands. Without `idf`, setup leaves out firmware builds (Muse's GIFs and simulator still work).

**After pulling the lab reorg, run `tools/lab setup` once.** Clones set up before it have a submodule update hook that names `tools/submodule-update.sh`, which moved to `apps/muse/tools/`; until setup rewrites it, `git submodule update` fails.

## Rules that keep the board safe

- Each app owns the whole flash ([`docs/FLASH_MAP.md`](docs/FLASH_MAP.md)): switching the board to another app erases it first (`tools/lab <app> flash --wipe`), so nothing of the last app stays. Ask the owner before a wipe: for Muse it means sending the SDK token and pairing again.
- Never erase the flash any other way (`idf.py erase-flash`, `esptool erase-flash`) without the owner's OK.
- Never pass, print or commit an SDK token (`mgst_…`); `tools/lab` refuses one as an argument.

Working on the repo, as a person or an agent: [`AGENTS.md`](AGENTS.md).
