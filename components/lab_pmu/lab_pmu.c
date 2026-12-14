/* The AXP2101's power outputs (lab_pmu.h). */
#include "lab_pmu.h"

#include "esp_check.h"
#include "esp_log.h"

static const char *TAG = "lab_pmu";

#define AXP2101_ADDR 0x34
#define REG_DCDC_ONOFF 0x80
#define REG_LDO_ONOFF0 0x90
#define REG_LDO_ONOFF1 0x91

static esp_err_t rd(i2c_master_dev_handle_t pmu, uint8_t reg, uint8_t *val)
{
    return i2c_master_transmit_receive(pmu, &reg, 1, val, 1, 100);
}

static esp_err_t read_rails(i2c_master_dev_handle_t pmu, lab_rails_t *r)
{
    ESP_RETURN_ON_ERROR(rd(pmu, REG_DCDC_ONOFF, &r->dcdc), TAG, "read DCDC");
    ESP_RETURN_ON_ERROR(rd(pmu, REG_LDO_ONOFF0, &r->ldo0), TAG, "read LDO");
    return rd(pmu, REG_LDO_ONOFF1, &r->ldo1);
}

static esp_err_t wr_changed(i2c_master_dev_handle_t pmu, uint8_t reg, uint8_t was, uint8_t val)
{
    const uint8_t buf[2] = { reg, val };
    return was == val ? ESP_OK : i2c_master_transmit(pmu, buf, sizeof(buf), 100);
}

static esp_err_t keep_rails(i2c_master_dev_handle_t pmu, unsigned keep)
{
    lab_rails_t was, now;
    ESP_RETURN_ON_ERROR(read_rails(pmu, &was), TAG, "AXP2101 not responding");
    const lab_rails_t want = lab_rails_keep(was, keep);
    ESP_RETURN_ON_ERROR(wr_changed(pmu, REG_DCDC_ONOFF, was.dcdc, want.dcdc), TAG, "write DCDC");
    ESP_RETURN_ON_ERROR(wr_changed(pmu, REG_LDO_ONOFF0, was.ldo0, want.ldo0), TAG, "write LDO");
    ESP_RETURN_ON_ERROR(wr_changed(pmu, REG_LDO_ONOFF1, was.ldo1, want.ldo1), TAG, "write LDO1");
    ESP_RETURN_ON_ERROR(read_rails(pmu, &now), TAG, "read back");
    ESP_LOGI(TAG, "power outputs: DCDC %02x -> %02x, LDO %02x %02x -> %02x %02x", was.dcdc, now.dcdc, was.ldo0,
             was.ldo1, now.ldo0, now.ldo1);
    ESP_RETURN_ON_FALSE(now.dcdc == want.dcdc && now.ldo0 == want.ldo0 && now.ldo1 == want.ldo1,
                        ESP_ERR_INVALID_RESPONSE, TAG, "the outputs didn't take: wanted %02x, %02x %02x", want.dcdc,
                        want.ldo0, want.ldo1);
    return ESP_OK;
}

esp_err_t lab_pmu_keep_rails(i2c_master_bus_handle_t bus, unsigned keep)
{
    i2c_master_dev_handle_t pmu;
    const i2c_device_config_t cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = AXP2101_ADDR,
        .scl_speed_hz = 400000,
    };
    ESP_RETURN_ON_ERROR(i2c_master_bus_add_device(bus, &cfg, &pmu), TAG, "AXP2101 device");
    esp_err_t err = keep_rails(pmu, keep);
    i2c_master_bus_rm_device(pmu);
    return err;
}
