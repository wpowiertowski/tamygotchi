# _template

The smallest ESP-IDF app for the Waveshare ESP32-S3-Touch-AMOLED-1.75C: the BSP brings up the display, the app draws a black screen with its name in dim grey and logs one line. `tools/lab new <name>` copies it to start a new app (apps/README.md).

## Run it

```sh
tools/lab _template build
tools/lab _template flash          # replaces whatever app is on the board
tools/lab _template monitor        # Ctrl-] quits
```

Build output, and the `sdkconfig` generated from `sdkconfig.defaults`, go to `build/_template/` at the repo root. Change settings in `sdkconfig.defaults`; `tools/lab _template menuconfig` edits only the generated copy.

## Flash and NVS

The partition table follows the lab's flash contract (docs/FLASH_MAP.md): the table at 0x10000, `nvs` at 0x11000 shared with Muse (which keeps its SDK token, pairing and Wi-Fi there), this app from 0x20000 to 16 MB. If the app needs NVS, use a namespace named after the app, and never erase on an init error:

```c
esp_err_t err = nvs_flash_init();
if (err != ESP_OK) {
    ESP_LOGE(TAG, "NVS: %s; not erasing it (docs/FLASH_MAP.md)", esp_err_to_name(err));
    return;
}
```

## Panel gotchas

From docs/KNOWLEDGE_BASE.md §7 and the Muse SDK's board driver:

- The CO5300 needs even-aligned update windows: start and end columns and rows on even pixels [V]. LVGL through the BSP handles it; a custom flush must round its areas.
- The visible area starts at column 6; the BSP's panel init sets the gap. A custom panel driver must call `esp_lcd_panel_set_gap(panel, 6, 0)` [S].
- Byte order: check with pure red, green and blue fills before trusting colours [S].
- Round 466 x 466 glass: keep content inside the inscribed circle, and dim static content (AMOLED burn-in).
