# apps

One directory per app of Tamygotchi, the lab. Each app is a complete firmware for the Waveshare 1.75C and the only thing on the board while it's flashed. `tools/lab <app> <command>` runs any of them; `tools/lab list` lists them (names starting with `_` are skipped).

## The app contract

Every `apps/<name>/` has:

- **`app.env`**, sourced by bash:

  ```sh
  APP_NAME=muse                 # the directory's name
  APP_KIND=muse-overlay         # muse-overlay | idf
  APP_DESC="Muse companion with push-to-talk and Tamy"
  APP_IDF=v6.0.3                # the ESP-IDF it builds with
  APP_TARGET=esp32s3
  APP_BOARD=waveshare-s3-175c
  APP_CI=1                      # 1: CI builds it
  APP_CI_VARIANTS=no-touch      # optional: CI also builds `tools/lab <app> build --no-touch`
                                # (each variant v: `build --v`, in build/<app>-v/)
  ```

- **`app.sh`**, executable. Its first argument is the command; `help` lists the commands, and `setup` (run by `tools/lab setup`) prepares anything the app needs, or nothing. It sources `tools/env.sh` (`here`, `py`, `die`, `use_idf`, `LAB_IDF`).
- **`README.md`**: what the app does and how to run it.
- **`DESIGN.md`**: requirements, dated decisions, the hardware it uses, milestones, open questions; status tags [V], [S], [A] as in `docs/KNOWLEDGE_BASE.md`.
- **Flash**: the app owns the whole flash ([`docs/FLASH_MAP.md`](../docs/FLASH_MAP.md)): its own partition table (the template's: table 0x8000, `nvs` 0x9000, app 0x10000), its own NVS namespaces, never erasing NVS on errors. `tools/lab` wipes the board when switching to it from another app (`--wipe`).
- **Power outputs**: at every start, switch off the power chip's outputs the app doesn't need (`lab_pmu_keep_rails()`, `components/lab_pmu`). It powers up with all of them on and remembers the last setting until it loses power, so a board's past decides otherwise. The template does this; Muse's SDK has its own.
- **`APP_PROJECT`** (optional): the project name its images carry, when it isn't `APP_NAME` (Muse's is `muse-gadget`); `tools/lab` tells the apps on a board apart by it.

## The two kinds

| Kind | What builds it | Build output | Example |
|---|---|---|---|
| `idf` | `idf.py` on the app's directory, through `tools/lib/idf_app.sh` | `build/<name>/` at the repo root, with its `sdkconfig` | `_template` |
| `muse-overlay` | the Muse Gadget SDK's `board.sh`, with our patches, avatar and sdkconfig overlay | where `board.sh` puts it, in the submodule | `muse` |

An `idf` app's `app.sh` is three lines that hand off to `tools/lib/idf_app.sh`, which gives it `build`, `flash [port]`, `monitor [port]`, `menuconfig`, `size`, `clean` and `setup`. Settings belong in `sdkconfig.defaults`; the generated `sdkconfig` stays in `build/<name>/`. Commit `dependencies.lock`; `managed_components/` is ignored.

## Adding an app

```sh
tools/lab new myapp          # copies apps/_template, names it myapp
tools/lab myapp build        # builds as is
```

Names are lowercase letters, digits and `_`, start with a letter, and are 15 characters at most: the name is also the app's NVS namespace. Then:

1. Fill in `APP_DESC` in `app.env`, the README and `DESIGN.md`.
2. Add the app to the table in the lab's `README.md`.
3. Leave `APP_CI=1` so CI builds it (`tools/lab list --ci-json` feeds CI's matrix). CI builds it, and runs `tools/lab <app> test` if it has `tests/`, when a change touches `apps/<app>/` (not only its markdown) or anything shared (`tools/ci_changes.sh`).
4. Add its layout to the table in `docs/FLASH_MAP.md`.
5. Shared code moves to `components/` when a second app needs it, not before.

## The template

[`_template`](_template/README.md) is the smallest ESP-IDF app that runs on the board: the BSP's display, a black screen with the app's name, one log line. Its `sdkconfig.defaults` has only the board's hardware lines and the flash contract; its README lists the panel gotchas. CI builds it like any app.
