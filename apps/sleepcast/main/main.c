/*
 * sleepcast: a bedside story player for the Waveshare ESP32-S3-Touch-AMOLED-1.75C.
 * One press, one story, in the dark (DESIGN.md).
 *
 * The main loop polls the buttons every 10 ms, collects taps, the player's
 * events and console commands, steps the state machine (sc_state) with them,
 * and carries out its actions. BOOT or a tap: the round's next story (with
 * none on the board, only the moon); PWR: stop.
 */
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>

#include "driver/usb_serial_jtag.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "sc_board.h"
#include "esp_heap_caps.h"
#include "sc_console.h"
#include "sc_player.h"
#include "sc_power.h"
#include "sc_ring.h"
#include "sc_state.h"
#include "sc_store.h"
#include "sc_ui.h"
#include "sdkconfig.h"

static const char *TAG = "sleepcast";

#if CONFIG_SC_TAP_TO_PLAY
#define SC_TAP_TO_PLAY true
#else
#define SC_TAP_TO_PLAY false
#endif

#define POLL_MS 10

#if CONFIG_SC_TOUCH
#define SC_TOUCH_ON true
#else
#define SC_TOUCH_ON false
#endif

#define USB_REATTACH_MS 2000   /* USB power this long with no computer talking: reattach once */
#define USB_SOON_MS 500        /* idle wait while a reattach is due */

#define RING_EVERY_MS 60000   /* the battery ring re-read while a story plays */

static sc_state_t s_state;
static int s_ring = -1;           /* the segments shown, -1: hidden */
static uint32_t s_ring_ms;
static bool s_usb;             /* USB power, as last read */
static bool s_usb_kicked;      /* reattached since it came */
static uint32_t s_usb_since, s_usb_checked;
static int s_story = -1;   /* the story picked last */
static QueueHandle_t s_player_events;
static TaskHandle_t s_main;

/* Something happened: the main loop, waiting while idle and dark, looks. */
static void IRAM_ATTR wake_main_from_isr(void)
{
    BaseType_t woken = pdFALSE;
    vTaskNotifyGiveFromISR(s_main, &woken);
    portYIELD_FROM_ISR(woken);
}

static void wake_main(void)
{
    xTaskNotifyGive(s_main);
}

static uint32_t now_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}

/* On the player's task: hand its events to the main loop. */
static void on_player_event(sc_event_t ev)
{
    xQueueSend(s_player_events, &ev, 0);
    wake_main();
}

/* The battery ring while a story plays (sc_ring.h): on, it reads the gauge
 * and shows what it says (hidden if the PMU doesn't answer); off, hidden. */
static void ring(bool on)
{
#if CONFIG_SC_BATTERY_RING
    int seg = -1;
    if (on) {
        const int pct = sc_board_battery_pct();
        seg = pct < 0 ? -1 : sc_ring_segments(pct);
        s_ring_ms = now_ms();
        if (seg != s_ring) {
            ESP_LOGI(TAG, "battery %d%%: ring %d of %d", pct, seg, SC_RING_SEGMENTS);
        }
    }
    if (seg != s_ring) {
        sc_ui_ring(seg);
        s_ring = seg;
    }
#else
    (void)on;
#endif
}

static void step(sc_event_t ev)
{
    sc_mode_t was = s_state.mode;
    unsigned act = sc_state_step(&s_state, ev, now_ms());
    if (ev != SC_EV_TICK || act || was != s_state.mode) {
        ESP_LOGI(TAG, "%s: %s -> %s%s%s%s%s%s%s%s", sc_event_name(ev), sc_mode_name(was), sc_mode_name(s_state.mode),
                 act & SC_ACT_GLYPH_ON ? " +glyph" : "", act & SC_ACT_NEXT_STORY ? " +next" : "",
                 act & SC_ACT_PLAY ? " +play" : "", act & SC_ACT_FADE_OUT ? " +fade" : "",
                 act & SC_ACT_STOP ? " +stop" : "", act & SC_ACT_PANEL_OFF ? " +dark" : "",
                 act & SC_ACT_DIM_OUT ? " +dim" : "");
    }
    if (act & SC_ACT_PLAY) {
        ring(true);   /* before the moon is drawn: in its first frame */
    }
    if (act & SC_ACT_GLYPH_ON) {
        sc_ui_glyph(s_state.glyph_count);
    }
    if (act & SC_ACT_NEXT_STORY) {
        s_story = sc_store_pick();
    }
    if (act & SC_ACT_PLAY) {
        const sc_story_t *st = sc_store_get(s_story);
        if (st) {
            ESP_LOGI(TAG, "story %d of %d: %s", s_story + 1, sc_store_count(), st->title);
            sc_player_play_story(st->path, st->ms);
        } else {
            /* No stories: nothing to play, and no test sound. Back to idle;
             * the moon stays its minute. */
            ESP_LOGW(TAG, "no stories to play: write some with `tools/lab sleepcast stories DIR`");
            const sc_event_t err = SC_EV_ERROR;
            xQueueSend(s_player_events, &err, 0);
        }
    }
    if (act & SC_ACT_FADE_OUT) {
        sc_player_fade_out(CONFIG_SC_FADE_OUT_MS);
        ring(false);   /* the story is ending */
    }
    if (act & SC_ACT_STOP) {
        sc_player_stop();
        ring(false);
    }
    if (act & SC_ACT_DIM_OUT) {
        sc_ui_off(CONFIG_SC_FADE_OUT_MS);   /* a stop: the moon dims with the audio */
    }
    if (act & SC_ACT_PANEL_OFF) {
        sc_ui_off(CONFIG_SC_GLOW_FADE_MS);
    }
}

/* USB power, read from the PMU on every wake from idle and every
 * CONFIG_SC_USB_CHECK_MS while awake: while it's there, no light sleep, so a
 * computer sees the board (ESP-IDF switches the USB port off in light sleep);
 * if one doesn't take the port within USB_REATTACH_MS, detach and attach
 * once. Asleep on battery nothing checks: no wake source says USB came (the
 * PMU's IRQ isn't wired), so a press of PWR, silent when idle, lets it see. */
static void usb_watch(uint32_t now)
{
    if (!s_usb_checked || now - s_usb_checked >= CONFIG_SC_USB_CHECK_MS) {
        s_usb_checked = now ? now : 1;
        bool usb = sc_board_vbus();
        if (usb != s_usb) {
            s_usb = usb;
            s_usb_since = now;
            s_usb_kicked = false;
            sc_power_usb(usb);
            ESP_LOGI(TAG, "USB power %s", usb ? "in: staying out of light sleep" : "out: light sleep again");
        }
    }
    if (s_usb && !s_usb_kicked && now - s_usb_since >= USB_REATTACH_MS) {
        s_usb_kicked = true;
        if (!usb_serial_jtag_is_connected()) {
            ESP_LOGI(TAG, "USB power but no computer talking: reattaching");
            sc_power_usb_reattach();
        }
    }
}

static void command(sc_cmd_t cmd)
{
    char detail[160];
    switch (cmd) {
    case SC_CMD_STATUS:
        snprintf(detail, sizeof(detail), "mode=%s glyph=%d glyphs=%u stories=%d story=%d touch=%s usb=%d",
                 sc_mode_name(s_state.mode), s_state.glyph, (unsigned)s_state.glyph_count, sc_store_count(),
                 s_story + 1, SC_TOUCH_ON ? "on" : "off", s_usb);
        sc_console_answer("status", ESP_OK, detail);
        break;
    case SC_CMD_PLAY:
        step(SC_EV_PLAY);
        snprintf(detail, sizeof(detail), "%s story=%d", sc_mode_name(s_state.mode), s_story + 1);
        sc_console_answer("play", ESP_OK, detail);
        break;
    case SC_CMD_STOP:
        step(SC_EV_STOP);
        sc_console_answer("stop", ESP_OK, sc_mode_name(s_state.mode));
        break;
    case SC_CMD_LIST:
        for (int i = 0; i < sc_store_count(); i++) {
            const sc_story_t *st = sc_store_get(i);
            printf("  %d %c %u:%02u  %s\n", i + 1, sc_store_played(i) ? '*' : ' ', (unsigned)(st->ms / 60000),
                   (unsigned)(st->ms / 1000 % 60), st->title);
        }
        snprintf(detail, sizeof(detail), "%d stories, %d played this round (*)", sc_store_count(),
                 sc_store_round_played());
        sc_console_answer("list", ESP_OK, detail);
        break;
    case SC_CMD_FLASHTEST: {
        esp_err_t err = sc_store_flash_test(detail, sizeof(detail));
        sc_console_answer("flashtest", err, detail);
        break;
    }
    case SC_CMD_POWER:
        sc_board_power(detail, sizeof(detail));
        sc_console_answer("power", ESP_OK, detail);
        break;
    case SC_CMD_CPU: {
#if CONFIG_FREERTOS_GENERATE_RUN_TIME_STATS && CONFIG_FREERTOS_USE_STATS_FORMATTING_FUNCTIONS
        char *stats = heap_caps_malloc(2048, MALLOC_CAP_DEFAULT);
        if (stats) {
            vTaskGetRunTimeStats(stats);
            printf("%s", stats);
            free(stats);
        }
        sc_console_answer("cpu", stats ? ESP_OK : ESP_ERR_NO_MEM, "since boot, per task");
#else
        sc_console_answer("cpu", ESP_ERR_NOT_SUPPORTED, "build without FreeRTOS run-time stats");
#endif
        break;
    }
    case SC_CMD_PM:
        sc_power_report(detail, sizeof(detail));
        sc_console_answer("pm", ESP_OK, detail);
        break;
    case SC_CMD_NONE:
        break;
    }
}

void app_main(void)
{
    s_main = xTaskGetCurrentTaskHandle();
    s_player_events = xQueueCreate(8, sizeof(sc_event_t));
    if (sc_power_init() != ESP_OK) {
        ESP_LOGW(TAG, "no power management: the CPU stays at full speed");
    }
    if (sc_ui_init() != ESP_OK) {
        ESP_LOGE(TAG, "no display; stopping");
        return;
    }
    sc_ui_set_wake(wake_main_from_isr);
    if (sc_board_init() != ESP_OK) {
        ESP_LOGE(TAG, "board init failed; stopping");
        return;
    }
    sc_board_set_wake(wake_main_from_isr);
    if (sc_player_init(on_player_event) != ESP_OK) {
        ESP_LOGE(TAG, "no audio; stopping");
        return;
    }
    if (sc_store_init() != ESP_OK) {
        ESP_LOGW(TAG, "no stories: BOOT only shows the moon");
    }
    if (sc_console_init(wake_main) != ESP_OK) {
        ESP_LOGW(TAG, "no console");
    }

    const sc_config_t cfg = {
        .tap_to_play = SC_TAP_TO_PLAY,
        .glyph_ms = CONFIG_SC_GLYPH_MS,
        .fade_out_ms = CONFIG_SC_FADE_OUT_MS,
    };
    sc_state_init(&s_state, &cfg, now_ms());
    ESP_LOGI(TAG, "up: %s; touch %s, tap to play %s, ceiling %d%%, fades %d/%d ms", sc_mode_name(s_state.mode),
             SC_TOUCH_ON ? "on" : "off (BOOT only)", cfg.tap_to_play ? "on" : "off", CONFIG_SC_VOLUME_CEILING,
             CONFIG_SC_FADE_IN_MS, CONFIG_SC_FADE_OUT_MS);

    for (;;) {
        sc_button_t b = sc_board_poll_buttons();
        if (b == SC_BTN_BOOT) {
            ESP_LOGI(TAG, "BOOT: play");
            step(SC_EV_PLAY);
        } else if (b == SC_BTN_PWR) {
            ESP_LOGI(TAG, "PWR: stop");
            step(SC_EV_STOP);
        }
        if (sc_ui_take_tap()) {
            ESP_LOGI(TAG, "tap");
            step(SC_EV_TAP);
        }
        sc_event_t ev;
        while (xQueueReceive(s_player_events, &ev, 0) == pdTRUE) {
            step(ev);
        }
        command(sc_console_take());
        step(SC_EV_TICK);
        sc_ui_tick(now_ms());
        usb_watch(now_ms());
        if (s_ring >= 0 && now_ms() - s_ring_ms >= RING_EVERY_MS) {
            ring(true);
        }

        /* 80 MHz while a story is on, no more (sc_power). With the moon only
         * glowing, the CPU drops to its idle clock between polls every 10 ms.
         * Idle and dark, buttons up: it sleeps until a button, a touch, the
         * player or the console wakes it; on battery with no timeout. On USB
         * it never light-sleeps, and wakes to see whether it's still there. */
        bool idle = s_state.mode == SC_IDLE && !s_state.glyph && !sc_ui_busy() && sc_board_buttons_up();
        sc_power_level(s_state.mode != SC_IDLE ? SC_POWER_AUDIO : SC_POWER_IDLE);
        if (idle) {
            sc_board_arm_wake();
            const TickType_t wait = !s_usb        ? portMAX_DELAY
                                    : !s_usb_kicked ? pdMS_TO_TICKS(USB_SOON_MS)
                                                    : pdMS_TO_TICKS(CONFIG_SC_USB_CHECK_MS);
            ulTaskNotifyTake(pdTRUE, wait);
            s_usb_checked = 0;   /* whatever woke it: look for USB now */
        } else {
            vTaskDelay(pdMS_TO_TICKS(POLL_MS));
        }
    }
}
