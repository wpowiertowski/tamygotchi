/*
 * sleepcast's story store: the `stories` partition, LittleFS, read-only,
 * written whole by `tools/lab sleepcast stories` (tools/pack_stories.py):
 * sNN.mp3 and stories.json, which lists them. S2's flash test is here too.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

#define SC_STORE_MAX 16        /* stories listed; more are left out */
#define SC_STORE_PATH_LEN 40   /* "/stories/s01.mp3" and room to spare */

typedef struct {
    char path[SC_STORE_PATH_LEN];
    char title[64];
    uint32_t ms;               /* its length, from stories.json */
} sc_story_t;

/* Mounts `stories` (read-only) and reads stories.json. ESP_ERR_NOT_FOUND
 * when there are none yet (an empty or unwritten partition). */
esp_err_t sc_store_init(void);

/* How many stories there are, and the i-th. */
int sc_store_count(void);
const sc_story_t *sc_store_get(int i);

/* One at random, not the one picked last time (when there's more than one);
 * -1 if there are none. */
int sc_store_pick(void);

/* S2: erase, write, read back and verify a pattern in the first sector of
 * `stories`, the first at 16 MB or above, a middle one and the last, leaving
 * them erased. Refuses to erase above 16 MB if the flash reads as if
 * addresses wrapped there. A line about it goes to why. */
esp_err_t sc_store_flash_test(char *why, size_t why_len);
