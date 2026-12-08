/*
 * sleepcast's console over the USB Serial/JTAG port: lines `>cmd` or
 * `>cmd=value`, answered `@<cmd> ok ...` or `@<cmd> error <why>`.
 * S1/S2 bring-up commands now (`>status`, `>tone`, `>flashtest`); the parent's
 * (`>list`, `>next=`, `>vol_max=`, `>play`, `>stop`) come in S5.
 */
#pragma once

#include "esp_err.h"

/* What a command line asks the main loop to do. */
typedef enum {
    SC_CMD_NONE,
    SC_CMD_STATUS,
    SC_CMD_TONE,        /* as a press would: start (the S1 tone) or stop */
    SC_CMD_FLASHTEST,   /* S2 */
} sc_cmd_t;

/* The driver, and a task reading lines. */
esp_err_t sc_console_init(void);

/* The next command, or SC_CMD_NONE. */
sc_cmd_t sc_console_take(void);

/* `@<name> ok <detail>` or `@<name> error <detail>`. */
void sc_console_answer(const char *name, esp_err_t err, const char *detail);
