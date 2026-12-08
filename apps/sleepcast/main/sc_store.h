/*
 * sleepcast's story store: the `stories` partition. S2: the test of flash
 * above 16 MB; S3 adds LittleFS, stories.json and the playlist position.
 */
#pragma once

#include <stddef.h>

#include "esp_err.h"

/* S2: erase, write, read back and verify a pattern in the first sector of
 * `stories`, the first at 16 MB or above, a middle one and the last, leaving
 * them erased. Refuses to erase above 16 MB if the flash reads as if
 * addresses wrapped there. A line about it goes to why. */
esp_err_t sc_store_flash_test(char *why, size_t why_len);
