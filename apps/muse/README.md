# muse

Tamygotchi's Muse app: a Tamagotchi-style Muse companion for the Waveshare ESP32-S3-Touch-AMOLED-1.75C: push-to-talk with Muse, replies as captions, Tamy the pixel character, Muse's background activity on the face, and Muse's own messages (a scheduled brief) on the gadget. It's an overlay on Meta's [Muse Gadget SDK](https://gadgets.muse.ai), pinned as a submodule at `third_party/muse-gadget-sdk`.

- Design, decisions and milestones: [`DESIGN.md`](DESIGN.md)
- Tamygotchi, the lab, and its other apps: [`../../README.md`](../../README.md)

## Setup

`tools/lab setup idf` once (see the lab README). For Muse it checks out the SDK and makes `git submodule update` apply `apps/muse/patches/` to it (`apps/muse/tools/submodule-update.sh`), including when the pin moves. The patches stay local and are never committed to the submodule; `git status` hides them (`ignore = dirty`). To see them: `git -C third_party/muse-gadget-sdk diff`.

## Commands

```sh
tools/lab muse help              # all of them
tools/lab muse preview           # strict compiles + Tamy's animations as GIFs in build/avatar-gifs
tools/lab muse sim               # the production UI with Tamy, as the 1.75C (F1..F7 states, Space to talk)
tools/lab muse shots             # headless PNG of every face in build/sim-shots
tools/lab muse sim-test          # the SDK's simulator tests
tools/lab muse activity-test     # the activity logic on the host, ASan/UBSan
tools/lab muse build             # firmware for the 1.75C
tools/lab muse flash             # finds the board on USB; replaces whatever app is on it
tools/lab muse token             # send your SDK token over serial (prompted, never stored here)
tools/lab muse monitor           # serial log, decoded against the build
```

- `TAMY_PROBE=1` on build, flash and monitor logs every Muse subscription event (milestones M2 and M4).
- `tools/lab muse log /dev/cu.usbmodem1201 build/logs/name.log --hours 8` records the board's log to a file (token and network names removed), through resets; the `.key.log` beside it has the probe, activity and connection lines.
- `tools/lab muse stock build` builds the SDK as shipped, for comparison.

## SDK token and pairing

Get an SDK token at [gadgets.muse.ai/settings/sdk-tokens](https://gadgets.muse.ai/settings/sdk-tokens). Send it with `tools/lab muse token` and paste it at the prompt, or `pbpaste | tools/lab muse token`; never as an argument (it would land in shell history, so `tools/lab` refuses it). Then pair in the Muse iPhone app under Settings > Devices (Developer mode on) > Add Device.

The token, the pairing and the Wi-Fi settings live in NVS, which every lab app keeps (`docs/FLASH_MAP.md`). Never erase the flash without the owner's OK.

## Changing the SDK

Edit it in `third_party/muse-gadget-sdk`, then `tools/lab muse save-patch apps/muse/patches/NNNN-name.patch` saves your edits as that patch, on top of the earlier ones.
