# Working in this repo

Tamygotchi: a lab of single-purpose firmware apps for the Waveshare ESP32-S3-Touch-AMOLED-1.75C. Read `README.md`, `apps/README.md`, `docs/FLASH_MAP.md` and the app's own `DESIGN.md` before changing an app.

## Layout: where things go

| Path | Holds |
|---|---|
| `apps/<name>/` | one app: `app.env`, `app.sh`, `README.md`, `DESIGN.md` and its sources (the contract: `apps/README.md`) |
| `apps/_template/` | the smallest ESP-IDF app; `tools/lab new` copies it. Keep it minimal and building |
| `apps/muse/` | the Muse app, an overlay on the Muse Gadget SDK: patches, Tamy's avatar, sdkconfig overlays, its tools |
| `components/` | ESP-IDF components shared by apps, only once a second app needs them |
| `docs/KNOWLEDGE_BASE.md` | facts about the board, shared by every app |
| `docs/FLASH_MAP.md` | the flash contract: each app owns the whole flash; switching wipes |
| `tools/` | the lab: `lab` (the entry point), `env.sh`, `lib/idf_app.sh`, `serial_log.py`, `ci_changes.sh` (which CI jobs a change needs) |
| `third_party/muse-gadget-sdk/` | the Muse SDK submodule, pinned; changed only through `apps/muse/patches/` |
| `build/` | everything generated (ignored) |

App-specific scripts live in the app (`apps/<name>/tools/`), not in `tools/`.

## Commands

```sh
tools/lab setup [idf]              # host tools, .venv (requirements.txt), ESP-IDF v6.0.3, each app's setup
tools/lab list                     # the apps
tools/lab new <name>               # a new ESP-IDF app from the template
tools/lab <app> help               # an app's commands
tools/lab <app> build              # every app builds this way
```

Toolchains live under `~/Developer` (ESP-IDF in `~/Developer/esp/esp-idf-v6`, tools in `~/Developer/esp/espressif`), never in `~/`. `tools/lab` finds them; `LAB_IDF` overrides.

## Docs conventions

- Status tags on facts: **[V]** verified against a primary source (a datasheet, the SDK at its pinned commit, a test on the board), **[S]** secondary or a sibling board, **[A]** assumption. Turn [A] into [V] when you check it, and say how.
- Decisions are dated (`2026-12-07: …`); history isn't rewritten. Add a dated line when something changes.
- Each app's `DESIGN.md` has requirements, decisions, hardware used, milestones (a table with "done when") and open questions.

## Code

- **C** for anything touching ESP-IDF, the BSP or LVGL (matches upstream, so snippets paste in). **C++** is fine for app logic; no exceptions or RTTI unless needed; wrap C headers in `extern "C"` (`docs/KNOWLEDGE_BASE.md` §6).
- Warnings are errors: ESP-IDF builds apps with `-Werror -Wall -Wextra`. The firmware's GCC warns where a host's clang doesn't; check with it (`tools/lab muse preview` does for the avatar).
- Where logic can run on the host, give it a host test under ASan and UBSan, and run it in CI (`apps/muse/tests/activity_test.c` is the example).
- Every `idf` app switches off the power outputs it doesn't need, at every start (`lab_pmu_keep_rails()`, `components/lab_pmu`; the template does it).
- Keep scripts small and explicit; `bash -n` them; no shims for old commands, update the docs instead.

## Safety

- **Never print, store or commit an SDK token** (`mgst_…`). Send it only through `tools/lab muse token`, which prompts; `tools/lab` refuses one as an argument. Logs go through `tools/serial_log.py`, which redacts tokens and Wi-Fi names; raw logs stay in `build/logs/`.
- **Flashing** goes through `tools/lab <app> flash`, after asking the owner. Each app owns the whole flash (`docs/FLASH_MAP.md`): flashing the same app keeps its data; switching to another app is refused unless `--wipe`, which erases the whole chip first (for Muse: its token, pairing and Wi-Fi go). Ask before every `--wipe`.
- **Never erase the flash any other way** (`idf.py erase-flash`, `esptool erase-flash`, `nvs_flash_erase()` on an error) without the owner's OK.
- Don't change the Muse SDK's pin, force-push, or rename the repo without asking.

## Changes

- Work on a branch and open a pull request; keep CI green (`.github/workflows/firmware.yml` builds Muse and every app with `APP_CI=1`).
- CI runs only what a change touches (`tools/ci_changes.sh`, tested by `tools/ci_changes_test.sh`):
  - Markdown-only changes start nothing.
  - An app's files run that app's jobs: its build, any variants its `app.env` lists in `APP_CI_VARIANTS` (sleepcast's `no-touch`), and its host tests if it has `tests/`.
  - `apps/muse/`, `third_party/` and `.gitmodules` run Muse's jobs.
  - Anything shared or unknown runs everything: `tools/`, `components/`, `.github/`, `requirements.txt`.
  - A new top-level area needs a rule there, or it runs everything.
  - Actions → firmware → "Run workflow" runs it all.
- Keep moves (`git mv`) and edits in separate commits, so history follows files.
- Muse SDK changes: edit the submodule, then `tools/lab muse save-patch apps/muse/patches/NNNN-name.patch`; never commit inside the submodule.
