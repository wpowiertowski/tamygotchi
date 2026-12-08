# The lab's flash map

**Each app owns the whole flash.** The board holds one app at a time, and nothing of another app stays on it: switching to a different app erases all 32 MB first. Decided by the owner on 2026-12-07 (below, history).

Board: Waveshare ESP32-S3-Touch-AMOLED-1.75C, 32 MB quad flash (`docs/KNOWLEDGE_BASE.md`). Status tags as there: [V] verified against a primary source, [S] secondary, [A] assumption.

## Rules for every lab app

1. **Its own partition table.** Nothing has to line up with another app. New apps start from `apps/_template`: ESP-IDF's usual places, the table at 0x8000, `nvs` at 0x9000 (0x6000), the app at 0x10000.
2. **Switching wipes.** `tools/lab <app> flash` reads which app the board holds (the project name in its image, `tools/board_app.py`). The same app is flashed over and keeps its data. A different app is refused unless the flash is given `--wipe`, which erases the whole chip first. Ask the owner before `--wipe`: it deletes the other app's data for good (for Muse: its SDK token, pairing and Wi-Fi).
3. **`--wipe` always erases**, whatever the board holds: use it to clean a board too.
4. **Data partitions are never flashed with the app** (no `FLASH_IN_PROJECT`). Each app has its own explicit command to write its data, and flashing the app again keeps it.
5. **NVS**: an app uses its own namespaces, named after it (15 characters at most). Never erase NVS automatically: no `nvs_flash_erase()` on an init error; log it and stop.
6. **After changing `sdkconfig.defaults`** (the table's offset, for example), `tools/lab <app> clean` first: ESP-IDF only fills options that `build/<app>/sdkconfig` doesn't have yet.
7. Never erase the flash in any other way (`idf.py erase-flash`, `esptool erase-flash`) without the owner's OK.

## Facts the rules rest on

- Flash above 16 MB reads and writes correctly on this board with ESP-IDF v6.0.3: erase, write, read back of sectors at 0x1000000, 0x1208000 and 0x1FFF000, with the sectors 16 MB below unchanged (addresses don't wrap) [V] (sleepcast S2, 2026-12-07).
- A board with a `factory` app and no `otadata` partition boots `factory`, even with another app's `otadata` left in flash [V] (sleepcast S1, before the first wipe).
- A board that was never wiped can hold stale partition tables: this one had the vendor's factory table at 0x8000 under Muse's at 0x10000. `tools/board_app.py` takes the table whose app is a valid image [V].
- The PMU (AXP2101) keeps its rail settings across flashes and wipes; only removing power resets them [V: sleepcast read the rails Muse had set after the wipe].

## The apps' layouts

| App | Table | NVS | App | Data |
|---|---|---|---|---|
| `muse` | 0x10000 | 0x11000, 0xC000 | `ota_0` 0x20000 and `ota_1` 0x420000, 4 MB each | `otadata` 0x1D000, `phy_init` 0x1F000, `prod_data`/`prod_bak` 0x820000, `apps` 0x830000 (2 MB), `files` 0xA30000 (4 MB), `mg_queue` 0xE30000 to 16 MB; the upper 16 MB unused (`esp32/partitions_muse.csv` at `440e06f`) [V] |
| `sleepcast` | 0x8000 | 0x9000, 0x6000 | `factory` 0x10000, 4 MB | `stories` 0x410000 to 0x2000000 (28 MB, LittleFS), written by `tools/lab sleepcast stories DIR` (only onto a board that holds sleepcast; only the blocks the stories need, the rest left as it was) |
| `_template` | 0x8000 | 0x9000, 0x6000 | `factory` 0x10000, 4 MB | none |

## Switching to Muse

Muse after another app starts from an erased board: send its SDK token (`tools/lab muse token`) and pair it in the Muse app again. Writing back a saved copy of Muse's NVS partition (0x11000, 0xC000) restores its token, pairing and Wi-Fi instead; such a copy holds the token: keep it outside the repo, never print or share it.

## History

Until 2026-12-07 the contract was the opposite: apps kept Muse's NVS (at 0x11000) and its `otadata` and `phy_init` (0x1D000 to 0x20000) intact, so Muse came back paired, and the upper 16 MB was a shared data area. The owner replaced it: when sleepcast is on the board there should be nothing of Muse on it.
