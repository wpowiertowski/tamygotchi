/* sleepcast's audio out (sc_player.h). */
#include "sc_player.h"

#include <math.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bsp/esp-bsp.h"
#include "driver/i2s_std.h"
#include "esp_check.h"
#include "esp_codec_dev.h"
#include "esp_codec_dev_defaults.h"
#include "decoder/esp_audio_dec_default.h"
#include "simple_dec/esp_audio_simple_dec.h"
#include "simple_dec/esp_audio_simple_dec_default.h"
#include "esp_log.h"
#include "esp_private/esp_clk.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "sdkconfig.h"

static const char *TAG = "sc_player";

#define RATE 24000
#define CHUNK 240                /* 10 ms of samples */
#define RAMP_MS 30               /* a stop's ramp: quick, but not a click */
#define SETTLE_MS 120            /* silence after the amp comes on, and before it goes off */
#define IN_LEN 2048              /* MP3 read from the file at a time: ~0.5 s at 32 kbps */
#define PCM_LEN 4608             /* decoded PCM; grown if a frame needs more */

typedef enum { CMD_STOP, CMD_STORY } cmd_kind_t;

typedef struct {
    cmd_kind_t kind;
    uint32_t ms;                 /* the story's length */
    char path[SC_STORE_PATH_LEN];
} cmd_t;

/* The fades, in software, on top of the codec's volume (the ceiling). */
typedef struct {
    uint32_t n;                  /* samples so far */
    uint32_t in_len;             /* the fade in, in samples (0: none) */
    float out;                   /* the fade out's gain: 1 down to 0 */
    float out_step;              /* per sample; 0 while not fading */
} env_t;

static esp_codec_dev_handle_t s_spk;
static QueueHandle_t s_cmds;   /* the task blocks on it: no polling, so the chip can sleep */
static sc_player_event_fn s_on_event;
static atomic_uint s_fade_ms;    /* nonzero: fade out over this */
static atomic_bool s_stop;       /* stop now (a short ramp) and close */
static atomic_bool s_open;
static int16_t s_buf[CHUNK];

static void emit(sc_event_t ev)
{
    if (s_on_event) {
        s_on_event(ev);
    }
}

static esp_err_t write_silence(uint32_t ms)
{
    memset(s_buf, 0, sizeof(s_buf));
    for (uint32_t n = 0; n < ms / 10; n++) {
        ESP_RETURN_ON_ERROR(esp_codec_dev_write(s_spk, s_buf, sizeof(s_buf)) == ESP_CODEC_DEV_OK ? ESP_OK : ESP_FAIL,
                            TAG, "write");
    }
    return ESP_OK;
}

/* The amp on without a click: open muted, let it settle on silence, unmute. */
static esp_err_t open_quietly(void)
{
    esp_codec_dev_sample_info_t fs = {
        .sample_rate = RATE,
        .channel = 1,
        .bits_per_sample = 16,
    };
    ESP_RETURN_ON_FALSE(esp_codec_dev_open(s_spk, &fs) == ESP_CODEC_DEV_OK, ESP_FAIL, TAG, "codec open");
    atomic_store(&s_open, true);
    esp_codec_dev_set_out_mute(s_spk, true);
    esp_codec_dev_set_out_vol(s_spk, CONFIG_SC_VOLUME_CEILING);
    ESP_RETURN_ON_ERROR(write_silence(SETTLE_MS), TAG, "settle");
    esp_codec_dev_set_out_mute(s_spk, false);
    return ESP_OK;
}

/* And off: silence first, so the amp switches on nothing. */
static void close_quietly(void)
{
    if (!atomic_load(&s_open)) {
        return;
    }
    (void)write_silence(SETTLE_MS);
    esp_codec_dev_set_out_mute(s_spk, true);
    esp_codec_dev_close(s_spk);
    atomic_store(&s_open, false);
}

/* Takes a fade out or a stop asked for since the last chunk. */
static void env_check(env_t *e)
{
    unsigned fade = atomic_exchange(&s_fade_ms, 0);
    if (fade) {
        e->out_step = 1.0f / (float)(RATE / 1000 * fade);
    }
    const float quick = 1.0f / (float)(RATE / 1000 * RAMP_MS);
    if (atomic_load(&s_stop) && e->out_step < quick) {
        e->out_step = quick;   /* a stop is quick, but not a click */
    }
}

/* The gain for the next sample. */
static inline float env_next(env_t *e)
{
    float in = e->n < e->in_len ? (float)e->n / (float)e->in_len : 1.0f;
    e->n++;
    if (e->out_step) {
        e->out = fmaxf(0.0f, e->out - e->out_step);
    }
    return in * e->out;
}

/* Decoded PCM, 16-bit, to mono in place: n frames of ch channels. */
static void to_mono(int16_t *pcm, size_t n, int ch)
{
    if (ch == 2) {
        for (size_t i = 0; i < n; i++) {
            pcm[i] = (int16_t)(((int32_t)pcm[2 * i] + pcm[2 * i + 1]) / 2);
        }
    }
}

/* Plays a story: the file through the MP3 decoder, faded in, at the volume
 * ceiling. STORY_END goes out when fade_out_ms are left (by its length in
 * stories.json) or at the file's end, whichever is first; the state machine
 * then fades it out. Returns early on a stop or at a fade's end. */
static esp_err_t story(const char *path, uint32_t ms)
{
    FILE *f = fopen(path, "rb");
    ESP_RETURN_ON_FALSE(f, ESP_ERR_NOT_FOUND, TAG, "can't open %s", path);
    esp_audio_simple_dec_cfg_t cfg = { .dec_type = ESP_AUDIO_SIMPLE_DEC_TYPE_MP3 };
    esp_audio_simple_dec_handle_t dec = NULL;
    uint8_t *in = malloc(IN_LEN);
    uint32_t pcm_len = PCM_LEN;
    uint8_t *pcm = malloc(pcm_len);
    esp_err_t err = ESP_OK;
    if (!in || !pcm) {
        err = ESP_ERR_NO_MEM;
    } else if (esp_audio_simple_dec_open(&cfg, &dec) != ESP_AUDIO_ERR_OK) {
        ESP_LOGE(TAG, "MP3 decoder");
        err = ESP_FAIL;
    }

    const uint32_t fade_out = CONFIG_SC_FADE_OUT_MS;
    const uint64_t end_at = ms > fade_out ? (uint64_t)(ms - fade_out) * (RATE / 1000) : 0;
    env_t e = { .in_len = RATE / 1000 * CONFIG_SC_FADE_IN_MS, .out = 1.0f };
    uint64_t played = 0, busy_us = 0;   /* busy: reading, decoding and shaping, not waiting on I2S */
    int mhz_min = esp_clk_cpu_freq() / 1000000, mhz_max = mhz_min;
    bool started = false, ending = false, done = false;
    int ch = 0;
    size_t have = 0;   /* bytes in `in` not yet taken by the decoder */
    while (err == ESP_OK && !done) {
        int64_t t0 = esp_timer_get_time();
        have += fread(in + have, 1, IN_LEN - have, f);
        busy_us += (uint64_t)(esp_timer_get_time() - t0);
        const bool eos = feof(f) || ferror(f);
        if (have == 0) {
            break;   /* the file's end */
        }
        esp_audio_simple_dec_raw_t raw = { .buffer = in, .len = have, .eos = eos };
        bool progress = false;
        while (raw.len && !done) {
            esp_audio_simple_dec_out_t out = { .buffer = pcm, .len = pcm_len };
            int64_t t1 = esp_timer_get_time();
            esp_audio_err_t r = esp_audio_simple_dec_process(dec, &raw, &out);
            busy_us += (uint64_t)(esp_timer_get_time() - t1);
            if (r == ESP_AUDIO_ERR_BUFF_NOT_ENOUGH) {
                uint8_t *bigger = realloc(pcm, out.needed_size);
                if (!bigger) {
                    err = ESP_ERR_NO_MEM;
                    break;
                }
                pcm = bigger;
                pcm_len = out.needed_size;
                continue;
            }
            if (r != ESP_AUDIO_ERR_OK) {
                ESP_LOGE(TAG, "%s: decoding failed (%d) after %u s", path, (int)r, (unsigned)(played / RATE));
                err = ESP_FAIL;
                break;
            }
            raw.buffer += raw.consumed;
            raw.len -= raw.consumed;
            progress |= raw.consumed || out.decoded_size;
            if (!out.decoded_size) {
                if (!raw.consumed) {
                    break;   /* it wants more than there is: read on */
                }
                continue;
            }
            if (!ch) {
                esp_audio_simple_dec_info_t info = { 0 };
                esp_audio_simple_dec_get_info(dec, &info);
                ESP_LOGI(TAG, "%s: %u Hz, %u ch, %u bit", path, (unsigned)info.sample_rate, (unsigned)info.channel,
                         (unsigned)info.bits_per_sample);
                if (info.sample_rate != RATE || info.bits_per_sample != 16 || info.channel < 1 || info.channel > 2) {
                    ESP_LOGE(TAG, "%s isn't 24 kHz: pack it with `tools/lab sleepcast stories`", path);
                    err = ESP_ERR_NOT_SUPPORTED;
                    break;
                }
                ch = info.channel;
            }
            int64_t t2 = esp_timer_get_time();
            int16_t *s16 = (int16_t *)pcm;
            const size_t n = out.decoded_size / sizeof(int16_t) / (size_t)ch;
            to_mono(s16, n, ch);
            env_check(&e);
            for (size_t k = 0; k < n; k++) {
                s16[k] = (int16_t)lroundf((float)s16[k] * env_next(&e));
            }
            busy_us += (uint64_t)(esp_timer_get_time() - t2);
            int mhz = esp_clk_cpu_freq() / 1000000;
            mhz_min = mhz < mhz_min ? mhz : mhz_min;
            mhz_max = mhz > mhz_max ? mhz : mhz_max;
            if (esp_codec_dev_write(s_spk, s16, (int)(n * sizeof(int16_t))) != ESP_CODEC_DEV_OK) {
                err = ESP_FAIL;
                break;
            }
            played += n;
            if (!started) {
                started = true;
                emit(SC_EV_STARTED);
            }
            if (!ending && played >= end_at) {
                ending = true;
                emit(SC_EV_STORY_END);
            }
            if (e.out <= 0.0f) {
                done = true;   /* faded or stopped */
            }
        }
        memmove(in, raw.buffer, raw.len);
        have = raw.len;
        if (eos && !progress) {
            break;   /* a tail the decoder won't take */
        }
    }
    if (err == ESP_OK && !ending && !done) {
        emit(SC_EV_STORY_END);   /* it ended before its listed length */
    }
    /* How much of real time the decoding took: the headroom at this clock. */
    const uint64_t audio_us = played * 1000000u / RATE;
    ESP_LOGI(TAG, "%s: %u.%u s played%s; decoding %u.%u %% of real time, CPU %d-%d MHz", path,
             (unsigned)(played / RATE), (unsigned)(played % RATE / (RATE / 10)), done ? ", faded or stopped" : "",
             audio_us ? (unsigned)(busy_us * 100 / audio_us) : 0u,
             audio_us ? (unsigned)(busy_us * 1000 / audio_us % 10) : 0u, mhz_min, mhz_max);
    if (dec) {
        esp_audio_simple_dec_close(dec);
    }
    free(in);
    free(pcm);
    fclose(f);
    return err;
}

static void task(void *arg)
{
    (void)arg;
    cmd_t p;
    for (;;) {
        xQueueReceive(s_cmds, &p, portMAX_DELAY);
        if (p.kind == CMD_STOP) {
            atomic_store(&s_stop, false);
            close_quietly();
            continue;
        }
        close_quietly();   /* still open from the last one (its silent fade): start clean */
        atomic_store(&s_stop, false);
        atomic_store(&s_fade_ms, 0);
        esp_err_t err = open_quietly();
        if (err == ESP_OK) {
            ESP_LOGI(TAG, "story %s, %u s, volume %d", p.path, (unsigned)(p.ms / 1000), CONFIG_SC_VOLUME_CEILING);
            err = story(p.path, p.ms);
        }
        if (err != ESP_OK) {
            close_quietly();
            emit(SC_EV_ERROR);
            continue;
        }
        (void)write_silence(SETTLE_MS);   /* then open, silent, until the state machine stops us */
    }
}

/* es8311_codec_new() leaves the ES8311 half on (its analog references up)
 * until the first story's close suspends it. Suspend it now, with the
 * driver's own es8311_suspend() sequence, so it's off from boot; each story's
 * open starts it as it would after a close. The amp is already off (the
 * driver's open sets the PA pin low). */
static void dac_suspend(const audio_codec_if_t *dac)
{
    static const uint8_t SUSPEND[][2] = {
        { 0x32, 0x00 }, { 0x17, 0x00 }, { 0x0E, 0xFF }, { 0x12, 0x02 }, { 0x14, 0x00 },
        { 0x0D, 0xFA }, { 0x15, 0x00 }, { 0x02, 0x10 }, { 0x00, 0x00 }, { 0x00, 0x1F },
        { 0x01, 0x30 }, { 0x01, 0x00 }, { 0x45, 0x00 }, { 0x0D, 0xFC }, { 0x02, 0x00 },
    };
    int err = 0;
    for (size_t i = 0; i < sizeof(SUSPEND) / sizeof(SUSPEND[0]); i++) {
        err |= dac->set_reg(dac, SUSPEND[i][0], SUSPEND[i][1]);
    }
    int pm = -1;
    dac->get_reg(dac, 0x0D, &pm);
    ESP_LOGI(TAG, "ES8311 (speaker) suspended until a story (0x0D: %02x)%s", pm & 0xFF, err ? ", with errors" : "");
}

esp_err_t sc_player_init(sc_player_event_fn on_event)
{
    s_on_event = on_event;
    ESP_RETURN_ON_FALSE(esp_audio_dec_register_default() == ESP_AUDIO_ERR_OK &&
                            esp_audio_simple_dec_register_default() == ESP_AUDIO_ERR_OK,
                        ESP_FAIL, TAG, "MP3 decoder");
    /* Output only, and running only while something plays: the codec library
     * enables the I2S channel when it opens and disables it when it closes, so
     * I2S, and the power lock it holds, are on only during audio (sc_power).
     * The BSP's bsp_audio_init() would set up input as well and leave both
     * running for good. The ES8311 as the BSP's speaker init sets it up. */
    i2s_chan_config_t chan = I2S_CHANNEL_DEFAULT_CONFIG(CONFIG_BSP_I2S_NUM, I2S_ROLE_MASTER);
    chan.auto_clear = true;
    i2s_chan_handle_t tx;
    ESP_RETURN_ON_ERROR(i2s_new_channel(&chan, &tx, NULL), TAG, "I2S channel");
    const i2s_std_config_t i2s = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(RATE),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO),
        .gpio_cfg = {
            .mclk = BSP_I2S_MCLK,
            .bclk = BSP_I2S_SCLK,
            .ws = BSP_I2S_LCLK,
            .dout = BSP_I2S_DOUT,
            .din = I2S_GPIO_UNUSED,
        },
    };
    ESP_RETURN_ON_ERROR(i2s_channel_init_std_mode(tx, &i2s), TAG, "I2S 24 kHz mono");

    audio_codec_i2s_cfg_t data_cfg = { .port = CONFIG_BSP_I2S_NUM, .tx_handle = tx };
    const audio_codec_data_if_t *data_if = audio_codec_new_i2s_data(&data_cfg);
    audio_codec_i2c_cfg_t ctrl_cfg = {
        .port = BSP_I2C_NUM,
        .addr = ES8311_CODEC_DEFAULT_ADDR,
        .bus_handle = bsp_i2c_get_handle(),
    };
    const audio_codec_ctrl_if_t *ctrl_if = audio_codec_new_i2c_ctrl(&ctrl_cfg);
    const audio_codec_gpio_if_t *gpio_if = audio_codec_new_gpio();
    ESP_RETURN_ON_FALSE(data_if && ctrl_if && gpio_if, ESP_ERR_NO_MEM, TAG, "codec interfaces");
    es8311_codec_cfg_t es8311 = {
        .ctrl_if = ctrl_if,
        .gpio_if = gpio_if,
        .codec_mode = ESP_CODEC_DEV_WORK_MODE_DAC,
        .pa_pin = BSP_POWER_AMP_IO,
        .use_mclk = true,
        .hw_gain = { .pa_voltage = 5.0, .codec_dac_voltage = 3.3 },
    };
    const audio_codec_if_t *dac = es8311_codec_new(&es8311);
    ESP_RETURN_ON_FALSE(dac, ESP_FAIL, TAG, "ES8311 not responding");
    dac_suspend(dac);
    esp_codec_dev_cfg_t out = { .dev_type = ESP_CODEC_DEV_TYPE_OUT, .codec_if = dac, .data_if = data_if };
    s_spk = esp_codec_dev_new(&out);
    ESP_RETURN_ON_FALSE(s_spk, ESP_FAIL, TAG, "ES8311");

    s_cmds = xQueueCreate(4, sizeof(cmd_t));
    ESP_RETURN_ON_FALSE(s_cmds, ESP_ERR_NO_MEM, TAG, "queue");
    ESP_RETURN_ON_FALSE(xTaskCreate(task, "sc_player", 8192, NULL, 5, NULL) == pdPASS, ESP_ERR_NO_MEM, TAG, "task");
    return ESP_OK;
}

void sc_player_play_story(const char *path, uint32_t ms)
{
    cmd_t c = { .kind = CMD_STORY, .ms = ms };
    snprintf(c.path, sizeof(c.path), "%s", path);
    xQueueSend(s_cmds, &c, 0);
}

void sc_player_fade_out(uint32_t ms)
{
    atomic_store(&s_fade_ms, ms ? ms : 1);
}

void sc_player_stop(void)
{
    atomic_store(&s_stop, true);   /* ends what's playing (a short ramp) */
    const cmd_t c = { .kind = CMD_STOP };
    xQueueSend(s_cmds, &c, 0);     /* then the codec closes: amp off, I2S off */
}
