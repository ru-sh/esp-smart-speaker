/**
 * @file i2s_driver.c
 * @brief I2S driver implementation for TX and RX
 */

#include "i2s_driver.h"
#include "board_config.h"
#include "esp_log.h"
#include <string.h>

static const char *TAG = "i2s_driver";

// I2S channel handles
static i2s_chan_handle_t tx_chan = NULL;
static i2s_chan_handle_t rx_chan = NULL;
static i2s_driver_config_t current_config = {0};
static bool is_initialized = false;
static bool is_started = false;

esp_err_t i2s_driver_init(const i2s_driver_config_t *config) {
    if (config == NULL) {
        ESP_LOGE(TAG, "Config is NULL");
        return ESP_ERR_INVALID_ARG;
    }
    
    if (is_initialized) {
        ESP_LOGD(TAG, "Reinitializing I2S...");
        i2s_driver_deinit();
    }
    
    ESP_LOGI(TAG, "Initializing I2S driver (%s)", 
             (config->role == I2S_ROLE_MASTER) ? "MASTER mode" : "SLAVE mode");
    ESP_LOGI(TAG, "  Dir: %s, Rate: %lu, Bits: %d, Ch: %d", 
             (config->direction == I2S_DIR_TX) ? "TX" : ((config->direction == I2S_DIR_RX) ? "RX" : "DUPLEX"),
             config->sample_rate, config->bits_per_sample, config->channels);
    
    // Create I2S channels
    i2s_role_t role = (config->role == I2S_ROLE_MASTER) ? I2S_ROLE_MASTER : I2S_ROLE_SLAVE;
    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, role);
    chan_cfg.dma_desc_num = config->dma_buffer_count;
    chan_cfg.dma_frame_num = (config->dma_buffer_size > 511) ? 511 : config->dma_buffer_size;
    chan_cfg.auto_clear = true;
    
    i2s_chan_handle_t *tx_handle_ptr = (config->direction & I2S_DIR_TX) ? &tx_chan : NULL;
    i2s_chan_handle_t *rx_handle_ptr = (config->direction & I2S_DIR_RX) ? &rx_chan : NULL;

    esp_err_t ret = i2s_new_channel(&chan_cfg, tx_handle_ptr, rx_handle_ptr);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to create I2S channels: %s", esp_err_to_name(ret));
        return ret;
    }
    
    // Configure TX if enabled
    if (tx_chan) {
        i2s_std_config_t tx_std_cfg = {
            .clk_cfg = {
                .sample_rate_hz = config->sample_rate,
                .clk_src = I2S_CLK_SRC_DEFAULT,
                .mclk_multiple = I2S_MCLK_MULTIPLE_512,
            },
            .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(
                (i2s_data_bit_width_t)config->bits_per_sample,
                (i2s_slot_mode_t)(config->channels == 1 ? I2S_SLOT_MODE_MONO : I2S_SLOT_MODE_STEREO)
            ),
            .gpio_cfg = {
                .mclk = I2S_GPIO_UNUSED,
                .bclk = I2S_BCK_PIN,
                .ws = I2S_WS_PIN,
                .dout = I2S_DATA_OUT_PIN,
                .din = I2S_GPIO_UNUSED,
            },
        };
        tx_std_cfg.slot_cfg.slot_mode = (config->channels == 1) ? I2S_SLOT_MODE_MONO : I2S_SLOT_MODE_STEREO;
        tx_std_cfg.slot_cfg.slot_mask = (config->channels == 1) ? I2S_STD_SLOT_LEFT : I2S_STD_SLOT_BOTH;

        ret = i2s_channel_init_std_mode(tx_chan, &tx_std_cfg);
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "Failed to init TX std mode");
            return ret;
        }
    }

    // Configure I2S standard mode for RX
    if (rx_chan) {
        i2s_std_config_t rx_std_cfg = {
            .clk_cfg = {
                .sample_rate_hz = config->sample_rate,
                .clk_src = I2S_CLK_SRC_DEFAULT,
                .mclk_multiple = I2S_MCLK_MULTIPLE_512,
            },
            .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(
                (i2s_data_bit_width_t)config->bits_per_sample,
                (i2s_slot_mode_t)(config->channels == 1 ? I2S_SLOT_MODE_MONO : I2S_SLOT_MODE_STEREO)
            ),
            .gpio_cfg = {
                .mclk = I2S_GPIO_UNUSED,
                .bclk = I2S_BCK_PIN,
                .ws = I2S_WS_PIN,
                .dout = I2S_GPIO_UNUSED,
                .din = I2S_DATA_IN_PIN,
            },
        };
        rx_std_cfg.slot_cfg.slot_mode = (config->channels == 1) ? I2S_SLOT_MODE_MONO : I2S_SLOT_MODE_STEREO;
        rx_std_cfg.slot_cfg.slot_mask = (config->channels == 1) ? I2S_STD_SLOT_LEFT : I2S_STD_SLOT_BOTH;

        ret = i2s_channel_init_std_mode(rx_chan, &rx_std_cfg);
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "Failed to init RX std mode");
            return ret;
        }
    }
    
    memcpy(&current_config, config, sizeof(i2s_driver_config_t));
    is_initialized = true;
    is_started = false;
    
    return ESP_OK;
}

esp_err_t i2s_driver_deinit(void) {
    if (!is_initialized) return ESP_OK;
    
    if (is_started) i2s_driver_stop();
    
    if (tx_chan) {
        i2s_del_channel(tx_chan);
        tx_chan = NULL;
    }
    if (rx_chan) {
        i2s_del_channel(rx_chan);
        rx_chan = NULL;
    }
    
    is_initialized = false;
    return ESP_OK;
}

esp_err_t i2s_driver_start(void) {
    if (!is_initialized) return ESP_ERR_INVALID_STATE;
    if (is_started) return ESP_OK;
    
    if (tx_chan) {
        ESP_ERROR_CHECK(i2s_channel_enable(tx_chan));
    }
    if (rx_chan) {
        ESP_ERROR_CHECK(i2s_channel_enable(rx_chan));
    }
    
    is_started = true;
    ESP_LOGI(TAG, "I2S driver started");
    return ESP_OK;
}

esp_err_t i2s_driver_stop(void) {
    if (!is_initialized || !is_started) return ESP_OK;
    
    if (tx_chan) i2s_channel_disable(tx_chan);
    if (rx_chan) i2s_channel_disable(rx_chan);
    
    is_started = false;
    ESP_LOGI(TAG, "I2S driver stopped");
    return ESP_OK;
}

esp_err_t i2s_driver_write(const void *data, size_t size, size_t *bytes_written, uint32_t timeout_ms) {
    if (data == NULL || size == 0) {
        ESP_LOGE(TAG, "Invalid arguments");
        return ESP_ERR_INVALID_ARG;
    }
    
    if (!is_initialized || !is_started) {
        return ESP_ERR_INVALID_STATE;
    }
    
    size_t written = 0;
    esp_err_t ret = i2s_channel_write(tx_chan, data, size, &written, 
                                      timeout_ms == portMAX_DELAY ? portMAX_DELAY : pdMS_TO_TICKS(timeout_ms));
    
    if (bytes_written != NULL) {
        *bytes_written = written;
    }
    
    return ret;
}

esp_err_t i2s_driver_read(void *data, size_t size, size_t *bytes_read, uint32_t timeout_ms) {
    if (data == NULL || size == 0) {
        ESP_LOGE(TAG, "Invalid arguments");
        return ESP_ERR_INVALID_ARG;
    }

    if (!is_initialized || !is_started) {
        return ESP_ERR_INVALID_STATE;
    }

    size_t read = 0;
    esp_err_t ret = i2s_channel_read(rx_chan, data, size, &read,
                                     timeout_ms == portMAX_DELAY ? portMAX_DELAY : pdMS_TO_TICKS(timeout_ms));
    
    if (ret != ESP_OK && ret != ESP_ERR_TIMEOUT) {
        ESP_LOGE(TAG, "i2s_channel_read failed: %s", esp_err_to_name(ret));
    } else if (ret == ESP_ERR_TIMEOUT) {
        ESP_LOGD(TAG, "i2s_channel_read timeout");
    }
    
    if (bytes_read != NULL) {
        *bytes_read = read;
    }

    return ret;
}

esp_err_t i2s_driver_clear_buffer(void) {
    if (!is_initialized) {
        return ESP_ERR_INVALID_STATE;
    }
    
    bool was_started = is_started;
    
    if (was_started) {
        i2s_driver_stop();
    }
    
    if (was_started) {
        i2s_driver_start();
    }
    
    return ESP_OK;
}

bool i2s_driver_is_active(void) {
    return is_initialized && is_started;
}

esp_err_t i2s_driver_get_config(i2s_driver_config_t *config) {
    if (config == NULL || !is_initialized) {
        return ESP_ERR_INVALID_ARG;
    }
    memcpy(config, &current_config, sizeof(i2s_driver_config_t));
    return ESP_OK;
}
