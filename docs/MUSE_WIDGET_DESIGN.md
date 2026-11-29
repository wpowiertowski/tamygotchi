# Tamygotchi: Muse Gadget Design

A Tamagotchi-style Muse companion on the Waveshare ESP32-S3-Touch-AMOLED-1.75C, built on Meta's official **Muse Gadget SDK**.

Status: design only. Nothing has been built or flashed. Status tags are the same as in `KNOWLEDGE_BASE.md`: [V] verified against a primary source, [S] secondary or third-party, [A] assumption.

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
| R4 | ⚠️ Partial. For its own voice notes, the gadget tracks `agent.status` / `task.status`; after 20 s it shows "Muse is working on it…", releases the turn, and later plays the late reply as its own turn, waking the screen. Status events for **other** requests are dropped (`"another request's status"` in `on_event`) | Surface all status events as a "working" mood and an activity list. Unverified: whether background work started elsewhere (Muse app, schedules) emits events on the gadget's subscription |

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

1. **Character:** our own `muse_pixel.c` (64 × 64, the same state set). Prototype in the SDK's desktop simulator (`esp32/simulator/`, CMake + SDL). Note the simulator window is 412 × 412 (SenseCAP Watcher), not 466 × 466.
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

## 6. Repository layout (proposal)

Keep the SDK as a pinned **git submodule** and keep our changes as an overlay. Upstream moves fast (last commit 2026-11-27), so a small, explicit diff is easier to rebase than a fork.

```
.
├── third_party/muse-gadget-sdk/   # submodule, pinned commit
├── tamy/
│   ├── avatar/muse_pixel.c        # our character (copied into the SDK's gitignored avatar dir at build)
│   ├── sdkconfig.tamygotchi       # last overlay
│   └── patches/                   # small upstream patches (R4 activity), applied with git apply
├── tools/build.sh                 # apply overlay → tools/muse/board.sh build s3 → flash
├── .github/workflows/firmware.yml # espressif/esp-idf-ci-action@v1, esp_idf_version v6.0.3
└── docs/
```

Never commit the SDK token. Pass it at build time or over serial.

---

## 7. Milestones

| # | Goal | Done when |
|---|---|---|
| M0 | Stock gadget | Web Flasher install, SDK token, paired in the Muse app; push-to-talk gives captions |
| M1 | Source build | `tools/muse/board.sh build s3` on IDF v6.0.3 matches M0 behaviour |
| M2 | Activity probe | Serial log of every `/chat/subscribe` event while Muse runs a background task started from the phone. Decides whether R4 needs only a UI patch or also `tamy.notify` |
| M3 | Own character | Tamygotchi `muse_pixel.c` in the simulator, then on device, every state animated |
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
