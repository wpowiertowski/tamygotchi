/* sleepcast's audio out (sc_player.h). */
#include "sc_player.h"

#include <math.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <string.h>

#include "bsp/esp-bsp.h"
#include "driver/i2s_std.h"
#include "esp_check.h"
#include "esp_codec_dev.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "sdkconfig.h"

static const char *TAG = "sc_player";

#define RATE 24000
#define CHUNK 240                /* 10 ms of samples */
#define RAMP_MS 30               /* the tone's own ramps, and a stop's */
#define SETTLE_MS 120            /* silence after the amp comes on, and before it goes off */
#define TONE_LEVEL 0.2f          /* about -14 dBFS: quiet, under the volume ceiling */

typedef struct {
    uint32_t hz, ms;
} play_t;

static esp_codec_dev_handle_t s_spk;
static QueueHandle_t s_play;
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

/* Plays the tone; returns early (ramped down) on a stop or at a fade's end. */
static esp_err_t tone(uint32_t hz, uint32_t ms)
{
    const uint32_t total = RATE / 1000 * ms, ramp = RATE / 1000 * RAMP_MS;
    float phase = 0, step = 2.0f * (float)M_PI * (float)hz / RATE;
    float gain = 1.0f, fade_step = 0;
    bool started = false;
    for (uint32_t i = 0; i < total;) {
        unsigned fade = atomic_exchange(&s_fade_ms, 0);
        if (fade) {
            fade_step = 1.0f / (float)(RATE / 1000 * fade);
        }
        if (atomic_load(&s_stop) && fade_step < 1.0f / ramp) {
            fade_step = 1.0f / ramp;   /* a stop is quick, but not a click */
        }
        for (int k = 0; k < CHUNK; k++, i++) {
            /* The tone's own ramps, times any fade. */
            float env = i < ramp ? (float)i / ramp : i >= total - ramp ? (float)(total - i) / ramp : 1.0f;
            if (i >= total) {
                env = 0;
            }
            gain = fade_step ? fmaxf(0.0f, gain - fade_step) : gain;
            s_buf[k] = (int16_t)(sinf(phase) * env * gain * TONE_LEVEL * 32767.0f);
            phase += step;
            if (phase > 2.0f * (float)M_PI) {
                phase -= 2.0f * (float)M_PI;
            }
        }
        ESP_RETURN_ON_FALSE(esp_codec_dev_write(s_spk, s_buf, sizeof(s_buf)) == ESP_CODEC_DEV_OK, ESP_FAIL, TAG,
                            "write");
        if (!started) {
            started = true;
            emit(SC_EV_STARTED);
        }
        if (gain <= 0.0f) {
            break;   /* faded or stopped */
        }
    }
    return ESP_OK;
}

static void task(void *arg)
{
    (void)arg;
    play_t p;
    for (;;) {
        if (xQueueReceive(s_play, &p, pdMS_TO_TICKS(50)) != pdTRUE) {
            if (atomic_exchange(&s_stop, false)) {
                close_quietly();
            }
            continue;
        }
        close_quietly();   /* still open from the last one (its silent fade): start clean */
        atomic_store(&s_stop, false);
        atomic_store(&s_fade_ms, 0);
        ESP_LOGI(TAG, "tone %u Hz, %u ms, volume %d", (unsigned)p.hz, (unsigned)p.ms, CONFIG_SC_VOLUME_CEILING);
        if (open_quietly() != ESP_OK || tone(p.hz, p.ms) != ESP_OK) {
            close_quietly();
            emit(SC_EV_ERROR);
            continue;
        }
        (void)write_silence(SETTLE_MS);
        emit(SC_EV_STORY_END);   /* the state machine fades (nothing left) and stops us */
    }
}

esp_err_t sc_player_init(sc_player_event_fn on_event)
{
    s_on_event = on_event;
    /* 16-bit mono at 24 kHz on the BSP's pins, before the BSP's speaker init
     * (which would set up 22050 Hz). */
    const i2s_std_config_t i2s = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(RATE),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO),
        .gpio_cfg = {
            .mclk = BSP_I2S_MCLK,
            .bclk = BSP_I2S_SCLK,
            .ws = BSP_I2S_LCLK,
            .dout = BSP_I2S_DOUT,
            .din = BSP_I2S_DSIN,
        },
    };
    ESP_RETURN_ON_ERROR(bsp_audio_init(&i2s), TAG, "I2S");
    s_spk = bsp_audio_codec_speaker_init();
    ESP_RETURN_ON_FALSE(s_spk, ESP_FAIL, TAG, "ES8311");
    s_play = xQueueCreate(1, sizeof(play_t));
    ESP_RETURN_ON_FALSE(s_play, ESP_ERR_NO_MEM, TAG, "queue");
    ESP_RETURN_ON_FALSE(xTaskCreate(task, "sc_player", 4096, NULL, 5, NULL) == pdPASS, ESP_ERR_NO_MEM, TAG, "task");
    return ESP_OK;
}

void sc_player_play_tone(uint32_t hz, uint32_t ms)
{
    const play_t p = { .hz = hz, .ms = ms };
    xQueueOverwrite(s_play, &p);
}

void sc_player_fade_out(uint32_t ms)
{
    atomic_store(&s_fade_ms, ms ? ms : 1);
}

void sc_player_stop(void)
{
    atomic_store(&s_stop, true);
}
