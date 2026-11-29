# tamygotchi

A Tamagotchi-style Muse companion for the Waveshare ESP32-S3-Touch-AMOLED-1.75C, built as an overlay on Meta's [Muse Gadget SDK](https://gadgets.muse.ai).

- Design: [`docs/MUSE_WIDGET_DESIGN.md`](docs/MUSE_WIDGET_DESIGN.md)
- Board notes: [`docs/KNOWLEDGE_BASE.md`](docs/KNOWLEDGE_BASE.md)

## Setup (once)

```sh
tools/setup.sh idf     # SDK submodule, brew tools, .venv, ESP-IDF v6.0.3 in ~/Developer/esp
```

Without `idf` you get everything except firmware builds (GIFs and the simulator work).

## Day to day

```sh
tools/preview.sh               # strict compiles + Tamy's animations as GIFs in build/avatar-gifs
tools/sim.sh run               # the production UI with Tamy, as the 1.75C (F1..F7 states, Space to talk)
tools/sim.sh shots             # headless PNG of every face in build/sim-shots
tools/build.sh build           # firmware for the 1.75C
tools/build.sh flash           # finds the board on USB
tools/build.sh token           # send your SDK token over serial (prompted, never stored here)
tools/build.sh monitor         # serial log, decoded against the build
```

`TAMY_PROBE=1` on build, flash and monitor logs every Muse subscription event (milestone M2).
`tools/build.sh stock build` builds the SDK as shipped, for comparison.

Get an SDK token at [gadgets.muse.ai/settings/sdk-tokens](https://gadgets.muse.ai/settings/sdk-tokens), then pair in the Muse app under Settings > Devices (Developer mode on).
