/* sleepcast's story store (sc_store.h). */
#include "sc_store.h"

#include <inttypes.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "esp_flash.h"
#include "esp_littlefs.h"
#include "esp_log.h"
#include "esp_partition.h"
#include "esp_random.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "sc_pick.h"

static const char *TAG = "sc_store";

#define SECTOR 4096
#define LOWER_16MB 0x1000000u
#define LABEL "stories"
#define BASE "/stories"
#define MANIFEST_MAX 16384
#define NVS_NS "sleepcast"

_Static_assert(SC_STORE_MAX <= SC_BAG_MAX, "a story is a bit in the bag");

static sc_story_t s_stories[SC_STORE_MAX];
static int s_count;
static sc_bag_t s_bag;      /* the round so far (sc_pick.h) */
static uint32_t s_set_id;   /* which stories the bag is for */
static nvs_handle_t s_nvs;  /* 0: no NVS, the bag lasts until a reboot */

/* The stories as written (files and lengths): a new set starts a new round. */
static uint32_t set_id(void)
{
    uint32_t h = 2166136261u;   /* FNV-1a */
    for (int i = 0; i < s_count; i++) {
        for (const char *c = s_stories[i].path; *c; c++) {
            h = (h ^ (uint8_t)*c) * 16777619u;
        }
        for (int k = 0; k < 4; k++) {
            h = (h ^ (uint8_t)(s_stories[i].ms >> (8 * k))) * 16777619u;
        }
    }
    return h;
}

/* The bag from NVS, if it's for these stories. NVS is never erased here: if
 * it won't open, the bag lasts until a reboot. */
static void bag_load(void)
{
    sc_bag_init(&s_bag);
    s_set_id = set_id();
    esp_err_t err = nvs_flash_init();
    if (err == ESP_OK) {
        err = nvs_open(NVS_NS, NVS_READWRITE, &s_nvs);
    }
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "NVS (%s): the round starts again at each boot", esp_err_to_name(err));
        s_nvs = 0;
        return;
    }
    uint32_t id = 0, played = 0;
    int32_t last = -1;
    if (nvs_get_u32(s_nvs, "bag_id", &id) == ESP_OK && id == s_set_id &&
        nvs_get_u32(s_nvs, "bag_played", &played) == ESP_OK && nvs_get_i32(s_nvs, "bag_last", &last) == ESP_OK) {
        s_bag.played = played;
        s_bag.last = last;
    }
}

static void bag_save(void)
{
    if (!s_nvs) {
        return;
    }
    esp_err_t err = nvs_set_u32(s_nvs, "bag_id", s_set_id);
    if (err == ESP_OK) {
        err = nvs_set_u32(s_nvs, "bag_played", s_bag.played);
    }
    if (err == ESP_OK) {
        err = nvs_set_i32(s_nvs, "bag_last", s_bag.last);
    }
    if (err == ESP_OK) {
        err = nvs_commit(s_nvs);
    }
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "saving the round: %s", esp_err_to_name(err));
    }
}

static uint32_t rnd(void)
{
    return esp_random();
}

/* stories.json: {"version":1,"rate":24000,"kbps":32,"stories":[{"file","title","ms","bytes"}]} */
static esp_err_t read_manifest(void)
{
    FILE *f = fopen(BASE "/stories.json", "r");
    if (!f) {
        ESP_LOGW(TAG, "no stories.json: write some with `tools/lab sleepcast stories DIR`");
        return ESP_ERR_NOT_FOUND;
    }
    char *text = malloc(MANIFEST_MAX + 1);
    size_t n = text ? fread(text, 1, MANIFEST_MAX, f) : 0;
    fclose(f);
    if (!text) {
        return ESP_ERR_NO_MEM;
    }
    text[n] = '\0';
    cJSON *root = cJSON_Parse(text);
    free(text);
    const cJSON *list = cJSON_GetObjectItemCaseSensitive(root, "stories");
    const cJSON *version = cJSON_GetObjectItemCaseSensitive(root, "version");
    if (!cJSON_IsArray(list) || !cJSON_IsNumber(version) || version->valueint != 1) {
        ESP_LOGE(TAG, "stories.json isn't one this firmware reads (version 1, a list of stories)");
        cJSON_Delete(root);
        return ESP_ERR_INVALID_VERSION;
    }
    const cJSON *item;
    cJSON_ArrayForEach(item, list) {
        const cJSON *file = cJSON_GetObjectItemCaseSensitive(item, "file");
        const cJSON *title = cJSON_GetObjectItemCaseSensitive(item, "title");
        const cJSON *ms = cJSON_GetObjectItemCaseSensitive(item, "ms");
        if (!cJSON_IsString(file) || strchr(file->valuestring, '/') || !cJSON_IsNumber(ms) || ms->valuedouble <= 0) {
            ESP_LOGW(TAG, "a story without a file or length: left out");
            continue;
        }
        if (s_count == SC_STORE_MAX) {
            ESP_LOGW(TAG, "more than %d stories: the rest are left out", SC_STORE_MAX);
            break;
        }
        sc_story_t *st = &s_stories[s_count];
        if (snprintf(st->path, sizeof(st->path), BASE "/%s", file->valuestring) >= (int)sizeof(st->path)) {
            ESP_LOGW(TAG, "%s: name too long, left out", file->valuestring);
            continue;
        }
        snprintf(st->title, sizeof(st->title), "%s", cJSON_IsString(title) ? title->valuestring : file->valuestring);
        st->ms = (uint32_t)ms->valuedouble;
        s_count++;
    }
    cJSON_Delete(root);
    return s_count ? ESP_OK : ESP_ERR_NOT_FOUND;
}

esp_err_t sc_store_init(void)
{
    const esp_vfs_littlefs_conf_t conf = {
        .base_path = BASE,
        .partition_label = LABEL,
        .read_only = 1,   /* written only from the computer, whole; never formatted here */
    };
    esp_err_t err = esp_vfs_littlefs_register(&conf);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "no stories (%s): write some with `tools/lab sleepcast stories DIR`", esp_err_to_name(err));
        return ESP_ERR_NOT_FOUND;
    }
    err = read_manifest();
    bag_load();
    size_t total = 0, used = 0;
    esp_littlefs_info(LABEL, &total, &used);
    ESP_LOGI(TAG, "%d stories, %u of %u KB; %d played this round", s_count, (unsigned)(used / 1024),
             (unsigned)(total / 1024), sc_bag_played(&s_bag, s_count));
    for (int i = 0; i < s_count; i++) {
        ESP_LOGI(TAG, "  %d: %s, %u:%02u%s", i + 1, s_stories[i].title, (unsigned)(s_stories[i].ms / 60000),
                 (unsigned)(s_stories[i].ms / 1000 % 60), sc_store_played(i) ? " (played)" : "");
    }
    return err;
}

int sc_store_count(void)
{
    return s_count;
}

const sc_story_t *sc_store_get(int i)
{
    return i >= 0 && i < s_count ? &s_stories[i] : NULL;
}

int sc_store_pick(void)
{
    int i = sc_bag_pick(&s_bag, s_count, rnd);
    if (i >= 0) {
        bag_save();
    }
    return i;
}

bool sc_store_played(int i)
{
    return i >= 0 && i < s_count && (s_bag.played & (1u << i));
}

int sc_store_round_played(void)
{
    return sc_bag_played(&s_bag, s_count);
}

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
    if (esp_littlefs_mounted(LABEL)) {
        snprintf(why, why_len, "stories are on it: the test would erase parts of them");
        return ESP_ERR_INVALID_STATE;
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
