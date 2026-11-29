# Tamygotchi: Muse Gadget Design

A Tamagotchi-style Muse companion on the Waveshare ESP32-S3-Touch-AMOLED-1.75C, built on Meta's official **Muse Gadget SDK**.

Status (2026-11-28): the SDK is a pinned submodule, the firmware with Tamy and the overlay builds for the 1.75C on ESP-IDF v6.0.3, and Tamy runs in the SDK's simulator as the 1.75C. On the board: flashed, paired with the Muse iPhone app, push-to-talk works (M1), and the M2 probe showed background activity reaches the gadget (§3.1). The board shipped with Waveshare's factory demo (ESP-Brookesia, IDF v5.5.5); a full flash backup was taken before the first flash and is kept outside the repo. Status tags are the same as in `KNOWLEDGE_BASE.md`: [V] verified against a primary source, [S] secondary or third-party, [A] assumption.

Researched: 2026-11-29, against `facebookincubator/muse-gadget-sdk` commit `440e06f` (2026-11-27), `esp32/version.txt` 1.0.0.

> Supersedes the 2026-11-15 design, which proposed a self-hosted bridge on the Meta Model API, and the Claude Duet evaluation. Both are in git history. The gadget SDK makes the bridge unnecessary.

---

## 1. Requirements

| # | Requirement |
|---|---|
| R1 | Push-to-talk: hold a hardware button, speak, release |
| R2 | Animated pixel-art Muse character whose mood follows agent state |
| R3 | Agent reply streamed and displayed as text |
| R4 | Asynchronous activity the agent performs is shown on the widget |

---

## 2. Muse Gadgets: what Meta provides

| Item | Detail | Status |
|---|---|---|
| What | "Open source devices you build yourself": ESP32, Linux and Zephyr device SDKs, Apache-2.0 | [V] gadgets.muse.ai, repo README |
| Owner | Meta Platforms (site footer, SDK terms, `facebookincubator` GitHub org) | [V] |
| This board | Listed on gadgets.muse.ai. SDK row: "Waveshare ESP32-S3-Touch-AMOLED-1.75C: UI, push-to-talk, settings, images" | [V] |
| Board profile | `esp32/devices/sdkconfig.muse-waveshare-s3-175c` (model ID `muse-gadget-waveshare-s3-175c`); driver `components/muse/boards/board_waveshare_s3_175c.c`; uses the Waveshare BSP `^3.0.0` | [V] |
| Toolchain | ESP-IDF **v6.0.3** only: "Other versions aren't supported" | [V] |
| Prebuilt firmware | Muse Gadget Web Flasher (Chrome or Edge on desktop) | [V] |
| Pairing | Muse app, Settings > Devices > Developer mode, then Add Device; BLE setup, press on the device to confirm | [V] |
| SDK token | Required to pair; from gadgets.muse.ai/settings/sdk-tokens; set in menuconfig or over serial (`>sdk_token=mgst_…`) | [V] |
| Terms | Personal, non-commercial use with your own Muse account; a token may be linked to at most 50 devices; devices may not be sold or presented as made or endorsed by Meta; the SDK "is not a supported product … may change, stop working, or be withdrawn at any time" | [V] gadgets.muse.ai/sdk-terms |
| Account | Muse account needed. Whether a paid Muse subscription is needed for SDK gadgets is not stated (Home Link is "included with an active Muse subscription in the United States only") | [V] / open |

### 2.1 How the firmware talks to Muse

From `components/muse/muse_chat_session.cpp` and `esp32/AGENTS.md` [V]:

```
 device ──TLS──► WebSocket /v1/noise ──► Noise handshake ──► multiplexed HTTP streams to the user's Muse VM
```

| Step | Route | Detail |
|---|---|---|
| Speech in | `POST /api/voice/dictation` | Mic streamed as **24 kHz PCM16** while the button is held; VM returns NDJSON transcripts (partials, then final). STT is server-side |
| Ask | `POST /chat/stream` | The final transcript (optionally with a photo) |
| Reply | `POST /chat/subscribe` (long-lived NDJSON) | Events with `seq`: `delta.message_start`, `delta.text_append`, `delta.message_done`, `message.assistant`, `agent.status`, `task.status`, `widget.state_updated` |
| Speech out | none by default | "Replies are text, shown as captions." `start_tts()` is the hook for your own TTS. Experimental live voice calls exist (`CONFIG_MUSE_REALTIME_VOICE`) |
| Commands | `link.register` / `link.invoke` | The gadget advertises commands; Muse calls them (e.g. `display.*`, `device.health`) |
| VM access | `GET /chat/history`, `GET /fs/raw/<path>`, `POST /fs/upload`, `GET /identity` | From firmware, via `noise_ctrl_req_open()`; up to 3 concurrent, 12 KB response frames |

---

## 3. Requirements against the SDK

| Req | SDK as shipped | Gap |
|---|---|---|
| R1 | ✅ Top button (PWR, via GPIO 3) held = voice note; release sends | None |
| R2 | ✅ `muse_pixel.c`: a procedural **64 × 64 pixel-art** renderer with an animation per state (boot, idle, listening, thinking, speaking, error, off, happy when petted). A custom renderer at `components/muse/avatar/muse_pixel.c` replaces the default | The character: the default "Jollybot" is Meta's and **not** covered by Apache-2.0, so Tamygotchi needs its own |
| R3 | ✅ Reply deltas stream as captions; swipe right to reread the latest reply | Layout is the SDK's |
| R4 | ⚠️ Partial. For its own voice notes, the gadget tracks `agent.status` / `task.status`; after 20 s it shows "Muse is working on it…", releases the turn, and later plays the late reply as its own turn, waking the screen. With no turn of its own running, `on_event()` hands everything to `pending_event()`, which ignores it unless a late reply is pending | Surface all status events as a "working" mood and an activity list. **M2: the events do arrive** for work started in the phone app (§3.1), but only while the chat connection is open, and the SDK closes it after 10 idle minutes. So: a UI change plus keeping the subscription open |

### 3.1 M2 findings: what the subscription carries (2026-11-28) [V]

Probe build on the 1.75C (`TAMY_PROBE=1`), a research request started from the Muse iPhone app with the gadget idle. 88 events in about 5.5 minutes, all on the gadget's own `/chat/subscribe`:

| Event | Count | What it carries |
|---|---|---|
| `agent.status` | 38 | `activity_code`: `online`, `working`, `responding`, `waiting_for_subagents`. `activity_text`: a short human label that changes every few seconds ("Researching comparison", "Checking retailers", "Building artifact"); `"online"` / `"is working"` / `"is responding"` for the generic codes. `activity_emoji`, `count` (sub-agents waited on), `message_id` of the request, `agent_id`, `session_id` |
| `task.status` | 33 | Per `task_id` (the root agent and each sub-agent), with `root_agent_id`. `status`: `pending_init` → `running` → `completed` → `not_found`; `active_subagent_count` on the root. Often sent two or three times in a burst: coalesce |
| `delta.message_start` / `delta.message_done` | 2 each | The reply streaming to the phone also streams here (`delta.text_append` counted: 8 and 1). No `message.assistant` row arrived during the capture |
| `chat.seen` | 7 | Read receipts from the phone |
| `node.disconnected` | 3 | Another node of the account dropping (not this gadget, which stayed up) |
| `reactions.updated`, `model_lock.updated`, `approvals.snapshot` | 1 each | Not in the SDK's documented list |

- **On subscribe** the VM sends a snapshot: `model_lock.updated`, `agent.status` (`online`), `task.status` (last root status, here `interrupted`), `approvals.snapshot`. Enough to set Tamy's mood at boot.
- **No parent message** on status events (`reply_to_message_id` / `parent_message_id` absent), so the SDK's "another request's status" check doesn't apply; they're ignored because the gadget is idle.
- **One request, two phases:** the root agent went `working` → `waiting_for_subagents` → `online`, then picked up the sub-agent's result as a new `message_id` and worked again (`Recording notes` … `Building artifact`).
- **Privacy:** `activity_text` names what the user asked about. That is the point of R4, but it is shown on a desk device; keep a setting to hide the text and show only the mood.

- **The subscription doesn't stay open.** `muse_chat_session.cpp` closes the chat connection after 10 minutes without a turn of the gadget's own (`IDLE_CLOSE_US`, logged `disconnect: idle`), whatever Muse is doing, and doesn't reconnect until the next push-to-talk. In the capture it connected at boot and closed at 605 s, three seconds after the last status; the follow-up work and its completion never reached the gadget. The control WebSocket (Link) stays up, but carries no chat events. Also seen later in the capture: `tasks.updated` (no `seq`) and `feed.updated`.

Consequence for the plan: R4 needs no `tamy.notify`, but it does need the subscription kept open, so M4 patches the idle close too. Options, cheapest on battery first: stay connected while the last `agent.status` is busy (but work started while disconnected is still missed); stay connected while on USB power; always stay connected (cost measured in M6). M4 maps `agent.status` to Tamy's working mood and `activity_text` to the activity line, with `task.status` (sub-agent count, completion) for the activity list.

---

## 4. Architecture

No bridge. The device talks directly to the user's Muse VM through the SDK.

```
 ┌──────────────── Waveshare 1.75C ─────────────────┐
 │  Muse SDK firmware (ESP-IDF v6.0.3)              │
 │   ├─ board_waveshare_s3_175c.c   (as upstream)   │
 │   ├─ muse UI + chat session      (+ R4 patch)    │──── Noise over WSS ────►  Muse VM
 │   ├─ muse_pixel.c                (Tamygotchi)    │                           (STT, agent, chat)
 │   └─ app.c commands              (+ tamy.*)      │
 └──────────────────────────────────────────────────┘
```

Changes by Tamygotchi, smallest first:

1. **Character:** our own `muse_pixel.c` (64 × 64, the same state set). Prototype in the SDK's desktop simulator (`esp32/simulator/`, CMake + SDL), which runs the production UI. Its default window is 412 × 412 (SenseCAP Watcher); `MUSE_SIM_BOARD=w175` gives this board's 466 × 466 round panel with side keys, and `tools/sim.sh` sets it.
2. **Config overlay:** `sdkconfig.tamygotchi`, loaded last in the `SDKCONFIG_DEFAULTS` chain (e.g. default volume, `CONFIG_MUSE_REPLY_NOTIFY`).
3. **Activity (R4):** a small patch to `muse_chat_session.cpp` `on_event()`. Status events that aren't ours go to the UI as "working" / "done" instead of being dropped. Plus an activity list screen.
4. **Pet mechanics:** mood and needs driven by activity and interaction, kept on the device (NVS).
5. **Optional command:** `tamy.notify(title, phase)` advertised in `link.register`, so Muse can post activity explicitly when asked to. This is the native replacement for the connector idea.

---

## 5. Firmware notes for this board (from the SDK) [V]

- **Buttons:** top = PWR, read on GPIO 3 through a BSS138 inverter and by the AXP2101; it is push-to-talk. Bottom = BOOT (GPIO 0): short press sleeps or wakes the screen, a 1.5 s hold powers off, a double press toggles Bluetooth setup.
- **Touch:** swipe between Latest reply, Main and Settings; drag on the avatar for volume; tap answer options when Muse offers them.
- **Display:** CO5300 needs even-aligned update windows; TE on GPIO 13; 118-line draw buffer (four bands).
- **Power:** on battery with the screen off, the CPU drops to the crystal clock and light-sleeps between button polls; PSRAM holds Wi-Fi, lwIP and BT buffers so the tunnel has DMA RAM.
- **Extras in the profile:** motion gestures (QMI8658), battery via `device.health`.
- **Gadget variant:** `s3-gadget` adds BLE audio, the "W175" catalog code, the avatar face synced from the user's Muse, and watchdogs plus boot guard.

---

## 6. Repository layout

Keep the SDK as a pinned **git submodule** and keep our changes as an overlay. Upstream moves fast (last commit 2026-11-27), so a small, explicit diff is easier to rebase than a fork.

```
.
├── third_party/muse-gadget-sdk/   # submodule, pinned at 440e06f
├── tamy/
│   ├── avatar/muse_pixel.c        # Tamy, our character; copied into the SDK's gitignored avatar dir
│   ├── sdkconfig.tamygotchi       # last sdkconfig overlay
│   ├── sdkconfig.probe            # M2 probe overlay (TAMY_PROBE=1)
│   └── patches/                   # small upstream patches, applied with git apply
│       ├── 0001-board-sh-extra-defaults.patch
│       └── 0002-chat-session-event-probe.patch
├── tools/
│   ├── setup.sh                   # submodule, brew tools, .venv; `idf` adds ESP-IDF v6.0.3
│   ├── env.sh                     # shared paths and overlay steps (sourced)
│   ├── submodule-update.sh        # git submodule update: revert patches, check out the pin, apply them
│   ├── build.sh                   # build | flash | monitor | token [s3]; `stock` for the SDK as shipped
│   ├── sim.sh                     # build | run | shots | test: the SDK simulator as the 1.75C
│   ├── preview.sh                 # strict compiles (host + firmware GCC) + GIFs of every animation
│   └── sdk_token.py               # SDK token over serial, the web flasher's handshake
├── .github/workflows/firmware.yml # avatar checks (ASan/UBSan, GIFs), then IDF v6.0.3 build
└── docs/
```

Toolchains live under `~/Developer`, not `~/`: ESP-IDF in `~/Developer/esp/esp-idf-v6`, its tools in `~/Developer/esp/espressif` (`IDF_TOOLS_PATH`). `tools/build.sh` uses them when no ESP-IDF is active (`TAMY_IDF` overrides). Build outputs: `esp32/build-muse-waveshare-s3-175c-tamy[-probe]/` in the submodule; `build/` (GIFs, simulator, screenshots) and `.venv/` in this repo, all ignored.

Never commit the SDK token. Pass it over serial (`>sdk_token=mgst_…`).

### 6.1 How the overlay hooks in

The patches live in the SDK's working tree only, never in a commit, so the pin stays upstream's commit. `tools/setup.sh` sets this clone's `submodule.third_party/muse-gadget-sdk.update` to `!tools/submodule-update.sh` (git refuses a command from `.gitmodules`), so `git submodule update` reverts the patches, checks out the recorded commit and applies them again; a patch that no longer fits stops the update with the SDK left clean. `.gitmodules` sets `ignore = dirty`, so `git status` shows only pin changes. `tools/build.sh` applies the patches before every build as well, which covers clones set up without `setup.sh`, and CI.

| Piece | Mechanism | Status |
|---|---|---|
| Avatar | The SDK builds `esp32/components/muse/avatar/muse_pixel.c` instead of its default when the file exists (`components/muse/CMakeLists.txt`, "Custom avatar" in the build log). That directory is gitignored upstream | [V] |
| sdkconfig | `board.sh` has no hook for extra overlays, so `0001-board-sh-extra-defaults.patch` adds `MUSE_EXTRA_DEFAULTS` (appended last to `SDKCONFIG_DEFAULTS`) and `MUSE_BUILD_SUFFIX` (build dir `build-muse-<profile>-tamy/`). The suffix matters: ESP-IDF applies defaults only to options missing from an existing `sdkconfig`, so a stock build dir would mask the overlay | [V] patch applies to `440e06f` |
| Overlay content | `CONFIG_MUSE_REPLY_NOTIFY=y` (wake and ping on a late voice-note reply). Model ID left as upstream so pairing is unaffected | [V] in the built `sdkconfig` |
| Event probe (M2) | `0002-chat-session-event-probe.patch` adds `CONFIG_TAMY_EVENT_PROBE` (default n) and one `tamy.probe` log line per `/chat/subscribe` event in `on_event()`: name, seq, turn phase, pending flag, parent message, and the payload of `agent.status` / `task.status`. Text deltas are counted, not printed. `TAMY_PROBE=1 tools/build.sh build` turns it on, in its own build dir | [V] builds; compiled out of normal builds |

### 6.2 Tamy, the character

`tamy/avatar/muse_pixel.c` keeps the default renderer's structure (palette blending, Q12 fields and LUTs, outline pass, `set_size` / `scale`, `muse_speaking.h` choreography), as `tools/muse/avatar_prompt.md` requires, and replaces the look:

- Egg-shaped mint body (superellipse, exponents 2.2 top / 2.7 base), sparse darker speckles from a stable hash, cream belly patch, nub arms, small feet; face drawn straight on the body (no hood or face panel); tall eyes with a two-pixel shine.
- A two-leaf sprout on the head, the character's tell: it unfurls at the end of BOOT, perks up and opens with the voice in LISTENING, twitches leaf by leaf in THINKING, flutters in working, wilts in ERROR, folds down in OFF and wiggles when petted.
- Per-mode schemes and the working scheme are the SDK defaults.

Checked: strict compile with host clang and with the firmware's `xtensa-esp32s3-elf-gcc` (the first firmware build failed on GCC's `maybe-uninitialized` for the sprout's limb structs, which clang doesn't flag; fixed, and `tools/preview.sh` now runs both compilers); ASan/UBSan over all 16 animations; GIFs of every animation reviewed; all 70 simulator tests pass with Tamy installed; headless 466 × 466 screenshots of every face. Not yet checked: frame time on the S3 (< 10 ms).

## 7. Milestones

| # | Goal | Done when |
|---|---|---|
| M0 | Stock gadget | Web Flasher install, SDK token, paired in the Muse app; push-to-talk gives captions. **Skipped:** went straight to M1 |
| M1 | Source build | `tools/muse/board.sh build s3` on IDF v6.0.3 matches M0 behaviour. **Builds** (with Tamy and the overlay: 2.36 MB, 44% of the 4 MB app partition free); **Done on the board** (2026-11-28): flashed, token over serial, paired from the iPhone app, push-to-talk gives captions |
| M2 | Activity probe | Serial log of every `/chat/subscribe` event while Muse runs a background task started from the phone. Decides whether R4 needs only a UI patch or also `tamy.notify`. **Done:** the events arrive, so no `tamy.notify`; the SDK's 10-minute idle close must be patched (§3.1) |
| M3 | Own character | Tamygotchi `muse_pixel.c` in the simulator, then on device, every state animated. **On host: done** (GIFs reviewed, simulator as the 1.75C); on device pending |
| M4 | Activity UI | Working mood plus activity list from M2's events |
| M5 | Pet layer | Mood and needs, persisted; reactions to touch and motion gestures |
| M6 | Power | Battery runtime measured (SDK has a power-test profile `sdkconfig.muse-waveshare-s3-175c-power-test`) |

---

## 8. Open questions and risks

| Item | Notes |
|---|---|
| Subscription and region | Not stated for SDK gadgets; check during M0 |
| SDK stability | "Not a supported product"; may change or be withdrawn. Pin the submodule and update deliberately |
| R4 coverage | Depends on what the subscription carries for work not started on the gadget (M2) |
| Upstream churn | Our patch to `muse_chat_session.cpp` may conflict on updates; keep it small |
| Avatar licence | Do not ship or publish the Jollybot avatar as ours |
| Text vs speech | Voice-note replies are text only unless we add TTS at `start_tts()` or enable experimental live calls |

---

## 9. References

- Muse Gadgets: https://gadgets.muse.ai
- Gadget SDK terms: https://gadgets.muse.ai/sdk-terms
- Muse Home Link: https://gadgets.muse.ai/home-link
- SDK repo: https://github.com/facebookincubator/muse-gadget-sdk
  - `esp32/README.md`, `esp32/AGENTS.md`
  - `esp32/devices/sdkconfig.muse-waveshare-s3-175c`, `…-175c-gadget`
  - `esp32/devices/guides/muse-waveshare-s3-175c.md`
  - `esp32/components/muse/boards/board_waveshare_s3_175c.c`
  - `esp32/components/muse/muse_chat_session.cpp`
  - `esp32/tools/muse/AVATAR_RECIPE.md`, `esp32/simulator/README.md`
- Web flasher: https://facebookincubator.github.io/muse-gadget-sdk/
