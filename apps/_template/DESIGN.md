# _template: design

Status tags as in docs/KNOWLEDGE_BASE.md: [V] verified against a primary source, [S] secondary or sibling board, [A] assumption.

## Requirements

| # | Requirement |
|---|---|
| R1 | |

## Decisions

Dated, newest last.

| Date | Decision | Why |
|---|---|---|
| | | |

## Hardware used

| Part | How | Status |
|---|---|---|
| Display (CO5300, QSPI) | BSP `bsp_display_start()`, LVGL | [V] builds |
| Power chip (AXP2101, I2C) | `lab_pmu_keep_rails()`: only the ESP32's and the codecs' outputs on | [V] builds; [V] on the board in sleepcast |

## Milestones

| # | Goal | Done when |
|---|---|---|
| M0 | Boots | Flashed on the 1.75C; the name shows, the log line appears |

## Open questions

| Item | Notes |
|---|---|
| | |
