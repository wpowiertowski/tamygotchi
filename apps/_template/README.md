# _template

The smallest ESP-IDF app for the Waveshare ESP32-S3-Touch-AMOLED-1.75C: the BSP brings up the display, the app draws a black screen with its name in dim grey and logs one line. `tools/lab new <name>` copies it to start a new app (apps/README.md).

## Run it

```sh
tools/lab _template build
tools/lab _template flash          # switching from another app needs --wipe (erases the board)
tools/lab _template monitor        # Ctrl-] quits
```

Build output, and the `sdkconfig` generated from `sdkconfig.defaults`, go to `build/_template/` at the repo root. Change settings in `sdkconfig.defaults`; `tools/lab _template menuconfig` edits only the generated copy.

## Flash and NVS

The app owns the whole flash (docs/FLASH_MAP.md): `partitions.csv` puts the table at 0x8000, `nvs` at 0x9000 and the app at 0x10000; add data partitions after the app, written by a command of their own, never with the app. Flashing the same app again keeps its data; switching the board to it from another app erases everything first (`flash --wipe`). After changing `sdkconfig.defaults`, run `tools/lab _template clean` first (ESP-IDF only fills options the generated `sdkconfig` doesn't have yet).

If the app needs NVS, use a namespace named after the app, and never erase on an init error:

```c
esp_err_t err = nvs_flash_init();
if (err != ESP_OK) {
    ESP_LOGE(TAG, "NVS: %s; not erasing it (docs/FLASH_MAP.md)", esp_err_to_name(err));
    return;
}
```

## Power outputs

`main.c` starts with `lab_pmu_keep_rails()` (`components/lab_pmu`): the power chip comes up with all its outputs on, and only two feed anything on this board. Keep the call, first thing after the I2C bus. `LAB_RAIL_ALDO1` is the audio codecs' output; leave it on for now even without audio (`lab_pmu.h` says why). Nothing here puts the panel, touch controller or codecs to sleep: for an app that runs on battery, see sleepcast (docs/KNOWLEDGE_BASE.md §7, "Panel sleep" and "Codecs at rest").

## Panel gotchas

From docs/KNOWLEDGE_BASE.md §7 and the BSP:

- The CO5300 needs even-aligned update windows: start and end columns and rows on even pixels [V]. LVGL through the BSP handles it; a custom flush must round its areas.
- The visible area starts at column 6; the BSP's panel init sets the gap. A custom panel driver must call `esp_lcd_panel_set_gap(panel, 6, 0)` [S].
- Byte order: check with pure red, green and blue fills before trusting colours [S].
- Round 466 x 466 glass: keep content inside the inscribed circle, and dim static content (AMOLED burn-in).
