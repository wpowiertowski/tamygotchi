/*
 * sleepcast's console over the USB Serial/JTAG port: lines `>cmd` or
 * `>cmd=value`, answered `@<cmd> ok ...` or `@<cmd> error <why>`.
 * `>play` and `>stop` as the buttons; `>list` the stories; and bring-up's
 * `>status`, `>flashtest`, `>power`, `>cpu`, `>pm`.
 */
#pragma once

#include "esp_err.h"

/* What a command line asks the main loop to do. */
typedef enum {
    SC_CMD_NONE,
    SC_CMD_STATUS,
    SC_CMD_PLAY,        /* as BOOT: a story at random (the tone with none), or the moon */
    SC_CMD_STOP,        /* as PWR: fade out what's playing */
    SC_CMD_LIST,        /* the stories on the board */
    SC_CMD_FLASHTEST,   /* S2 */
    SC_CMD_POWER,       /* the chip's temperature, USB, battery, charger */
    SC_CMD_CPU,         /* each task's share of the CPU since boot */
    SC_CMD_PM,          /* the clock now, and time in each power mode */
} sc_cmd_t;

/* The driver, and a task reading lines; on_cmd runs (on that task) after
 * each command is queued, to wake the main loop. */
esp_err_t sc_console_init(void (*on_cmd)(void));

/* The next command, or SC_CMD_NONE. */
sc_cmd_t sc_console_take(void);

/* `@<name> ok <detail>` or `@<name> error <detail>`. */
void sc_console_answer(const char *name, esp_err_t err, const char *detail);
