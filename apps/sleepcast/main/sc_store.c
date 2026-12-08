/* sleepcast's story store (sc_store.h). */
#include "sc_store.h"

#include <inttypes.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_flash.h"
#include "esp_log.h"
#include "esp_partition.h"

static const char *TAG = "sc_store";

#define SECTOR 4096
#define LOWER_16MB 0x1000000u

static uint8_t pattern(uint32_t addr, size_t i)
{
    /* Depends on the address, so a write that lands elsewhere shows. */
    return (uint8_t)((i * 7u) ^ (addr >> 12) ^ 0x5Au);
}

/* One sector at off in p: erase, check erased, write, read back. Above 16 MB,
 * the sector 16 MB below must not change (it would if addresses wrapped). */
static esp_err_t test_sector(const esp_partition_t *p, uint32_t off, uint8_t *buf, uint8_t *alias_before,
                             uint8_t *alias_after, char *why, size_t why_len)
{
    const uint32_t addr = p->address + off;
    const bool high = addr >= LOWER_16MB;
    const uint32_t alias = high ? addr - LOWER_16MB : addr;
    esp_err_t err;
#define FAIL(...)                                  \
    do {                                           \
        snprintf(why, why_len, __VA_ARGS__);       \
        ESP_LOGE(TAG, "%s", why);                  \
        return err != ESP_OK ? err : ESP_FAIL;     \
    } while (0)

    if (high) {
        err = esp_flash_read(NULL, alias_before, alias, SECTOR);
        if (err != ESP_OK) FAIL("read 0x%08" PRIx32 ": %s", alias, esp_err_to_name(err));
    }
    err = esp_partition_read(p, off, buf, SECTOR);
    if (err != ESP_OK) FAIL("read 0x%08" PRIx32 ": %s", addr, esp_err_to_name(err));
    if (high && !memcmp(buf, alias_before, SECTOR) && buf[0] != 0xFF) {
        err = ESP_FAIL;
        FAIL("0x%08" PRIx32 " reads like 0x%08" PRIx32 ": addresses may wrap at 16 MB; not erasing", addr, alias);
    }

    err = esp_partition_erase_range(p, off, SECTOR);
    if (err != ESP_OK) FAIL("erase 0x%08" PRIx32 ": %s", addr, esp_err_to_name(err));
    err = esp_partition_read(p, off, buf, SECTOR);
    if (err != ESP_OK) FAIL("read 0x%08" PRIx32 ": %s", addr, esp_err_to_name(err));
    for (size_t i = 0; i < SECTOR; i++) {
        if (buf[i] != 0xFF) {
            err = ESP_FAIL;
            FAIL("0x%08" PRIx32 " not erased at +%u", addr, (unsigned)i);
        }
    }

    for (size_t i = 0; i < SECTOR; i++) {
        buf[i] = pattern(addr, i);
    }
    err = esp_partition_write(p, off, buf, SECTOR);
    if (err != ESP_OK) FAIL("write 0x%08" PRIx32 ": %s", addr, esp_err_to_name(err));
    memset(buf, 0, SECTOR);
    err = esp_partition_read(p, off, buf, SECTOR);
    if (err != ESP_OK) FAIL("read back 0x%08" PRIx32 ": %s", addr, esp_err_to_name(err));
    for (size_t i = 0; i < SECTOR; i++) {
        if (buf[i] != pattern(addr, i)) {
            err = ESP_FAIL;
            FAIL("0x%08" PRIx32 " read back wrong at +%u", addr, (unsigned)i);
        }
    }

    if (high) {
        err = esp_flash_read(NULL, alias_after, alias, SECTOR);
        if (err != ESP_OK) FAIL("read 0x%08" PRIx32 ": %s", alias, esp_err_to_name(err));
        if (memcmp(alias_before, alias_after, SECTOR)) {
            err = ESP_FAIL;
            FAIL("0x%08" PRIx32 " changed when 0x%08" PRIx32 " was written: addresses wrap", alias, addr);
        }
    }

    err = esp_partition_erase_range(p, off, SECTOR);   /* leave it as found: erased, for LittleFS */
    if (err != ESP_OK) FAIL("erase 0x%08" PRIx32 " after: %s", addr, esp_err_to_name(err));
    if (high) {
        ESP_LOGI(TAG, "0x%08" PRIx32 ": erased, written, read back, erased; 0x%08" PRIx32 " untouched", addr, alias);
    } else {
        ESP_LOGI(TAG, "0x%08" PRIx32 ": erased, written, read back, erased", addr);
    }
    return ESP_OK;
#undef FAIL
}

esp_err_t sc_store_flash_test(char *why, size_t why_len)
{
    const esp_partition_t *p =
        esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_LITTLEFS, "stories");
    if (!p) {
        snprintf(why, why_len, "no stories partition");
        return ESP_ERR_NOT_FOUND;
    }
    uint32_t chip = 0;
    esp_flash_get_size(NULL, &chip);
    ESP_LOGI(TAG, "stories at 0x%08" PRIx32 ", %" PRIu32 " KB; flash %" PRIu32 " MB", p->address, p->size / 1024,
             chip >> 20);
    if (p->address + p->size <= LOWER_16MB) {
        snprintf(why, why_len, "stories ends below 16 MB (0x%08" PRIx32 "): nothing above it to test", p->address);
        return ESP_ERR_INVALID_STATE;
    }

    uint8_t *buf = malloc(SECTOR), *before = malloc(SECTOR), *after = malloc(SECTOR);
    esp_err_t err = buf && before && after ? ESP_OK : ESP_ERR_NO_MEM;
    /* The first sector, then the first one at 16 MB or above: its alias is the
     * bootloader at 0x0, which no erased sector looks like, so wrapping would
     * show there before any other sector above 16 MB is erased. Then a
     * middle one and the last. */
    const uint32_t first_high = p->address >= LOWER_16MB ? 0 : LOWER_16MB - p->address;
    const uint32_t offs[] = { 0, first_high, (p->size / 2) & ~(uint32_t)(SECTOR - 1), p->size - SECTOR };
    for (size_t i = 0; err == ESP_OK && i < sizeof(offs) / sizeof(offs[0]); i++) {
        err = test_sector(p, offs[i], buf, before, after, why, why_len);
    }
    if (err == ESP_OK) {
        snprintf(why, why_len, "first, first above 16 MB, middle, last sectors of stories (0x%08" PRIx32 "-0x%08" PRIx32 ") ok",
                 p->address, p->address + p->size - 1);
    } else if (err == ESP_ERR_NO_MEM) {
        snprintf(why, why_len, "out of memory");
    }
    free(buf);
    free(before);
    free(after);
    return err;
}
