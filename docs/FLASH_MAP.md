# The lab's flash map

The lab's apps take turns on one board by being flashed over each other: each flash replaces the bootloader, the partition table and the app. This contract keeps what has to survive those switches intact: the Muse SDK token, its pairing and Wi-Fi settings (all in NVS), and the lab's shared data.

Board: Waveshare ESP32-S3-Touch-AMOLED-1.75C, 32 MB quad flash (`docs/KNOWLEDGE_BASE.md`). Status tags as there: [V] verified against a primary source, [S] secondary, [A] assumption.

## What Muse uses [V]

From `esp32/sdkconfig.defaults` (`CONFIG_PARTITION_TABLE_OFFSET=0x10000`) and `esp32/partitions_muse.csv` at the pinned SDK commit `440e06f`; the 1.75C profile builds with that table.

| Name | Type | SubType | Offset | Size | End |
|---|---|---|---|---|---|
| (bootloader) | | | 0x0 | up to 0x10000 | 0x10000 |
| (partition table) | | | 0x10000 | 0x1000 | 0x11000 |
| `nvs` | data | nvs | 0x11000 | 0xC000 | 0x1D000 |
| `otadata` | data | ota | 0x1D000 | 0x2000 | 0x1F000 |
| `phy_init` | data | phy | 0x1F000 | 0x1000 | 0x20000 |
| `ota_0` | app | ota_0 | 0x20000 | 4 MB | 0x420000 |
| `ota_1` | app | ota_1 | 0x420000 | 4 MB | 0x820000 |
| `prod_data` | data | 0x40 | 0x820000 | 0x1000 | 0x821000 |
| `prod_bak` | data | 0x41 | 0x821000 | 0x1000 | 0x822000 |
| `apps` | data | littlefs | 0x830000 | 2 MB | 0xA30000 |
| `files` | data | littlefs | 0xA30000 | 4 MB | 0xE30000 |
| `mg_queue` | data | 0x4D | 0xE30000 | 0x1D0000 | **0x1000000** |

**The upper 16 MB (0x1000000 to 0x2000000) is unused by Muse.**

NVS namespaces the Muse SDK opens at `440e06f` [V], not necessarily all: `muse`, `muse_battery`, `muse_bench`, `muse_boot`, `muse_clock`, `muse_f2`, `muse_spk`, `mg`, `mg_face`, `mg_smp`, `nimble_bond`, `epd154g`; Link (pairing, the SDK token, Wi-Fi credentials) and ESP-IDF's own Wi-Fi and PHY storage live in the same partition.

## Rules for every lab app

1. `CONFIG_PARTITION_TABLE_OFFSET=0x10000`.
2. `nvs` at 0x11000, size 0xC000, the same as Muse. Each app uses its own NVS namespaces, named after the app (15 characters at most: `<app>` or `<app>_<what>`). Never open Muse's namespaces (`muse*`, `mg*`, `nimble_bond` and the others above, nor Link's). Never erase NVS automatically: no `nvs_flash_erase()` on an init error (`ESP_ERR_NVS_NO_FREE_PAGES`, `ESP_ERR_NVS_NEW_VERSION_FOUND`); log the error and stop instead.
3. Leave 0x1D000 to 0x20000 alone: that's Muse's `otadata` and `phy_init`. An app that needs `phy_init` lists it at Muse's offset, 0x1F000, size 0x1000.
4. 0x20000 to 0x1000000 belongs to whichever app is flashed: its app partition(s) and any private data.
5. 0x1000000 to 0x2000000, the upper 16 MB, is the lab's shared data area. Apps carve named partitions there, listed in the table below. Reading and writing above 16 MB is [A] until tested (32-bit flash addressing on the S3, `docs/KNOWLEDGE_BASE.md` §5.1); brief 2 (sleepcast) tests it.
6. Data partitions are never flashed together with an app (no `FLASH_IN_PROJECT`). Each app has its own explicit command to write its data.
7. Never run `idf.py erase-flash` or `esptool erase_flash` without the owner's OK: it wipes the Muse token, the pairing and all lab data.

The template's table (`apps/_template/partitions.csv`) is the base: `nvs` as above and one `factory` app from 0x20000 to 0x1000000.

## The shared data area (0x1000000 to 0x2000000)

| Name | Offset | Size | Owner | Status |
|---|---|---|---|---|
| `stories` | 0x1000000 | 16 MB | sleepcast (LittleFS, written by `tools/lab sleepcast stories`) | planned; brief 2's S2 tests reading and writing up here first |

## Switching apps

- Flashing an app writes the bootloader at 0x0, its table at 0x10000 and its app at 0x20000; NVS and the upper 16 MB stay as they were. Flashing Muse back writes Muse's table, its `ota_data_initial.bin` at 0x1D000 (so it boots `ota_0`) and the app.
- Whether Muse comes back still paired, with its token, after another app has been flashed is [A] until brief 2 tests it. It should, as long as the other app kept to rules 1 to 3.
- An app that starts Wi-Fi with ESP-IDF's defaults stores its station config in NVS (`nvs.net80211`), which Muse's Wi-Fi also uses: whether that disturbs Muse's reconnect is [A]. Until it's tested, such an app sets `CONFIG_ESP_WIFI_NVS_ENABLED=n`.
