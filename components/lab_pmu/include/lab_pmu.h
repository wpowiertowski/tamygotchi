/*
 * The AXP2101's power outputs: keep the ones an app needs, switch the rest
 * off. The chip powers up with them all on, and keeps whatever was last set
 * across resets and flashes until it loses power, so what's on depends on the
 * board's past: every app sets them at every start.
 *
 *     ESP_ERROR_CHECK(bsp_i2c_init());
 *     lab_pmu_keep_rails(bsp_i2c_get_handle(), LAB_RAIL_ALDO1);
 */
#pragma once

#include "driver/i2c_master.h"
#include "esp_err.h"
#include "lab_rails.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Keeps the rails in keep (lab_rail_t bits; DCDC1, the ESP32's own, always)
 * and switches every other output off, then reads them back. Logs before and
 * after. On an error the outputs may be as they were; an app can go on.
 *
 * Keep LAB_RAIL_ALDO1 even in an app without audio, for now: the codecs share
 * the I2C bus with this chip and the touch controller, and whether the bus
 * still works with them unpowered is untested. */
esp_err_t lab_pmu_keep_rails(i2c_master_bus_handle_t bus, unsigned keep);

#ifdef __cplusplus
}
#endif
