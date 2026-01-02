/**
 * @file i2c_manager.c
 * @brief I2C bus management implementation
 */

#include "i2c_manager.h"
#include "board_config.h"
#include "esp_log.h"
#include "driver/i2c.h"

static const char *TAG = "i2c_manager";
static bool i2c_initialized = false;

esp_err_t i2c_manager_init(void) {
    if (i2c_initialized) {
        ESP_LOGW(TAG, "I2C already initialized");
        return ESP_OK;
    }

    ESP_LOGI(TAG, "Initializing I2C master on port %d", I2C_MASTER_NUM);

    i2c_config_t conf = {
        .mode = I2C_MODE_MASTER,
        .sda_io_num = I2C_SDA_PIN,
        .scl_io_num = I2C_SCL_PIN,
        .sda_pullup_en = GPIO_PULLUP_ENABLE,
        .scl_pullup_en = GPIO_PULLUP_ENABLE,
        .master.clk_speed = I2C_FREQ_HZ,
    };

    esp_err_t ret = i2c_param_config(I2C_MASTER_NUM, &conf);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to configure I2C parameters: %s", esp_err_to_name(ret));
        return ret;
    }

    ret = i2c_driver_install(I2C_MASTER_NUM, conf.mode, 0, 0, 0);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to install I2C driver: %s", esp_err_to_name(ret));
        return ret;
    }

    i2c_initialized = true;
    ESP_LOGI(TAG, "I2C initialized successfully (SDA: GPIO%d, SCL: GPIO%d, Freq: %d Hz)",
             I2C_SDA_PIN, I2C_SCL_PIN, I2C_FREQ_HZ);

    // Scan for devices
    i2c_scan_bus();

    return ESP_OK;
}

esp_err_t i2c_manager_deinit(void) {
    if (!i2c_initialized) {
        ESP_LOGW(TAG, "I2C not initialized");
        return ESP_OK;
    }

    esp_err_t ret = i2c_driver_delete(I2C_MASTER_NUM);
    if (ret == ESP_OK) {
        i2c_initialized = false;
        ESP_LOGI(TAG, "I2C deinitialized");
    } else {
        ESP_LOGE(TAG, "Failed to delete I2C driver: %s", esp_err_to_name(ret));
    }
    return ret;
}

esp_err_t i2c_manager_write(uint8_t device_addr, const uint8_t *data, size_t len) {
    if (!i2c_initialized) {
        ESP_LOGE(TAG, "I2C not initialized");
        return ESP_ERR_INVALID_STATE;
    }

    if (data == NULL || len == 0) {
        ESP_LOGE(TAG, "Invalid parameters");
        return ESP_ERR_INVALID_ARG;
    }

    i2c_cmd_handle_t cmd = i2c_cmd_link_create();
    i2c_master_start(cmd);
    i2c_master_write_byte(cmd, (device_addr << 1) | I2C_MASTER_WRITE, true);
    for (size_t i = 0; i < len; i++) {
        i2c_master_write_byte(cmd, data[i], true);
    }
    i2c_master_stop(cmd);

    esp_err_t ret = i2c_master_cmd_begin(I2C_MASTER_NUM, cmd, pdMS_TO_TICKS(I2C_TIMEOUT_MS));
    i2c_cmd_link_delete(cmd);

    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "I2C write failed to device 0x%02X: %s", device_addr, esp_err_to_name(ret));
    }

    return ret;
}

esp_err_t i2c_manager_read(uint8_t device_addr, uint8_t *data, size_t len) {
    if (!i2c_initialized) {
        ESP_LOGE(TAG, "I2C not initialized");
        return ESP_ERR_INVALID_STATE;
    }

    if (data == NULL || len == 0) {
        ESP_LOGE(TAG, "Invalid parameters");
        return ESP_ERR_INVALID_ARG;
    }

    i2c_cmd_handle_t cmd = i2c_cmd_link_create();
    i2c_master_start(cmd);
    i2c_master_write_byte(cmd, (device_addr << 1) | I2C_MASTER_READ, true);
    
    for (size_t i = 0; i < len; i++) {
        if (i == len - 1) {
            i2c_master_read_byte(cmd, &data[i], I2C_MASTER_NACK);
        } else {
            i2c_master_read_byte(cmd, &data[i], I2C_MASTER_ACK);
        }
    }
    
    i2c_master_stop(cmd);

    esp_err_t ret = i2c_master_cmd_begin(I2C_MASTER_NUM, cmd, pdMS_TO_TICKS(I2C_TIMEOUT_MS));
    i2c_cmd_link_delete(cmd);

    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "I2C read failed from device 0x%02X: %s", device_addr, esp_err_to_name(ret));
    }

    return ret;
}

esp_err_t i2c_manager_write_read(uint8_t device_addr,
                                 const uint8_t *write_data, size_t write_len,
                                 uint8_t *read_data, size_t read_len) {
    if (!i2c_initialized) {
        ESP_LOGE(TAG, "I2C not initialized");
        return ESP_ERR_INVALID_STATE;
    }

    if (write_data == NULL || write_len == 0 || read_data == NULL || read_len == 0) {
        ESP_LOGE(TAG, "Invalid parameters");
        return ESP_ERR_INVALID_ARG;
    }

    i2c_cmd_handle_t cmd = i2c_cmd_link_create();
    
    // Write phase
    i2c_master_start(cmd);
    i2c_master_write_byte(cmd, (device_addr << 1) | I2C_MASTER_WRITE, true);
    for (size_t i = 0; i < write_len; i++) {
        i2c_master_write_byte(cmd, write_data[i], true);
    }
    
    // Read phase (repeated start)
    i2c_master_start(cmd);
    i2c_master_write_byte(cmd, (device_addr << 1) | I2C_MASTER_READ, true);
    
    for (size_t i = 0; i < read_len; i++) {
        if (i == read_len - 1) {
            i2c_master_read_byte(cmd, &read_data[i], I2C_MASTER_NACK);
        } else {
            i2c_master_read_byte(cmd, &read_data[i], I2C_MASTER_ACK);
        }
    }
    
    i2c_master_stop(cmd);

    esp_err_t ret = i2c_master_cmd_begin(I2C_MASTER_NUM, cmd, pdMS_TO_TICKS(I2C_TIMEOUT_MS));
    i2c_cmd_link_delete(cmd);

    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "I2C write-read failed for device 0x%02X: %s", 
                 device_addr, esp_err_to_name(ret));
    }

    return ret;
}

esp_err_t i2c_write_byte(uint8_t device_addr, uint8_t reg_addr, uint8_t data) {
    uint8_t write_buf[2] = {reg_addr, data};
    return i2c_manager_write(device_addr, write_buf, 2);
}

esp_err_t i2c_read_byte(uint8_t device_addr, uint8_t reg_addr, uint8_t *data) {
    if (data == NULL) {
        ESP_LOGE(TAG, "Data pointer is NULL");
        return ESP_ERR_INVALID_ARG;
    }

    return i2c_manager_write_read(device_addr, &reg_addr, 1, data, 1);
}

esp_err_t i2c_scan_bus(void) {
    if (!i2c_initialized) {
        ESP_LOGE(TAG, "I2C not initialized");
        return ESP_ERR_INVALID_STATE;
    }

    ESP_LOGI(TAG, "Scanning I2C bus...");
    int devices_found = 0;

    for (uint8_t addr = 1; addr < 127; addr++) {
        i2c_cmd_handle_t cmd = i2c_cmd_link_create();
        i2c_master_start(cmd);
        i2c_master_write_byte(cmd, (addr << 1) | I2C_MASTER_WRITE, true);
        i2c_master_stop(cmd);

        esp_err_t ret = i2c_master_cmd_begin(I2C_MASTER_NUM, cmd, pdMS_TO_TICKS(50));
        i2c_cmd_link_delete(cmd);

        if (ret == ESP_OK) {
            ESP_LOGI(TAG, "  Found device at address 0x%02X", addr);
            devices_found++;
            
            // Identify known devices
            if (addr == AIC3204_I2C_ADDR) {
                ESP_LOGI(TAG, "    -> AIC3204 Audio Codec");
            } else if (addr == XU316_I2C_ADDR) {
                ESP_LOGI(TAG, "    -> XU316 Audio Processor");
            }
        }
    }

    if (devices_found == 0) {
        ESP_LOGW(TAG, "No I2C devices found");
    } else {
        ESP_LOGI(TAG, "I2C scan complete. Found %d device(s)", devices_found);
    }

    return ESP_OK;
}
