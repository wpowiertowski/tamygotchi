/* sleepcast's console (sc_console.h). */
#include "sc_console.h"

#include <stdio.h>
#include <string.h>

#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#include "esp_check.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

static const char *TAG = "sc_console";

static QueueHandle_t s_cmds;
static void (*s_on_cmd)(void);

static void handle_line(const char *line)
{
    static const struct {
        const char *text;
        sc_cmd_t cmd;
    } CMDS[] = {
        { ">status", SC_CMD_STATUS },
        { ">play", SC_CMD_PLAY },
        { ">stop", SC_CMD_STOP },
        { ">list", SC_CMD_LIST },
        { ">flashtest", SC_CMD_FLASHTEST },
        { ">power", SC_CMD_POWER },
        { ">cpu", SC_CMD_CPU },
        { ">pm", SC_CMD_PM },
    };
    if (line[0] != '>') {
        return;   /* not for us: the console's other traffic */
    }
    for (size_t i = 0; i < sizeof(CMDS) / sizeof(CMDS[0]); i++) {
        if (!strcmp(line, CMDS[i].text)) {
            xQueueSend(s_cmds, &CMDS[i].cmd, 0);
            if (s_on_cmd) {
                s_on_cmd();
            }
            return;
        }
    }
    const char *name = line + 1;
    printf("@%.*s error unknown\n", (int)strcspn(name, "="), name);
}

static void task(void *arg)
{
    (void)arg;
    char line[64];
    size_t len = 0;
    for (;;) {
        char c;
        if (usb_serial_jtag_read_bytes(&c, 1, portMAX_DELAY) != 1) {
            continue;
        }
        if (c == '\r' || c == '\n') {
            line[len] = '\0';
            if (len) {
                handle_line(line);
            }
            len = 0;
        } else if (len < sizeof(line) - 1) {
            line[len++] = c;
        }
    }
}

esp_err_t sc_console_init(void (*on_cmd)(void))
{
    s_on_cmd = on_cmd;
    usb_serial_jtag_driver_config_t cfg = USB_SERIAL_JTAG_DRIVER_CONFIG_DEFAULT();
    ESP_RETURN_ON_ERROR(usb_serial_jtag_driver_install(&cfg), TAG, "driver");
    usb_serial_jtag_vfs_use_driver();   /* logs and answers through the same driver */
    s_cmds = xQueueCreate(4, sizeof(sc_cmd_t));
    ESP_RETURN_ON_FALSE(s_cmds, ESP_ERR_NO_MEM, TAG, "queue");
    ESP_RETURN_ON_FALSE(xTaskCreate(task, "sc_console", 3072, NULL, 3, NULL) == pdPASS, ESP_ERR_NO_MEM, TAG, "task");
    return ESP_OK;
}

sc_cmd_t sc_console_take(void)
{
    sc_cmd_t cmd = SC_CMD_NONE;
    if (s_cmds) {
        xQueueReceive(s_cmds, &cmd, 0);
    }
    return cmd;
}

void sc_console_answer(const char *name, esp_err_t err, const char *detail)
{
    printf("@%s %s%s%s\n", name, err == ESP_OK ? "ok" : "error", detail && detail[0] ? " " : "",
           detail ? detail : "");
    fflush(stdout);
}
