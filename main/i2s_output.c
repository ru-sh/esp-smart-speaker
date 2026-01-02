/**
 * @file i2s_output.c
 * @brief I2S TX operations implementation
 */

#include "i2s_output.h"
#include "board_config.h"
#include "esp_log.h"
#include <string.h>

static const char *TAG = "i2s_output";

// I2S channel handle
static i2s_chan_handle_t tx_chan = NULL;
static i2s_output_config_t current_config = {0};
static bool is_initialized = false;
static bool is_started = false;

esp_err_t i2s_output_init(const i2s_output_config_t *config) {
    if (config == NULL) {
        ESP_LOGE(TAG, "Config is NULL");
        return ESP_ERR_INVALID_ARG;
    }
    
    if (is_initialized) {
        ESP_LOGW(TAG, "Already initialized, deinitializing first");
        i2s_output_deinit();
    }
    
    ESP_LOGI(TAG, "Initializing I2S TX channel (SLAVE mode - XU316 is master)");
    ESP_LOGI(TAG, "  Sample rate: %lu Hz", config->sample_rate);
    ESP_LOGI(TAG, "  Bits per sample: %d", config->bits_per_sample);
    ESP_LOGI(TAG, "  Channels: %d", config->channels);
    ESP_LOGI(TAG, "  DMA buffers: %d x %d frames", config->dma_buffer_count, config->dma_buffer_size);
    
    // Create I2S TX channel in SLAVE mode (XU316 generates BCLK and WS clocks)
    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_SLAVE);
    chan_cfg.dma_desc_num = config->dma_buffer_count;
    // Limit DMA frame num to 511 (hardware limitation)
    chan_cfg.dma_frame_num = (config->dma_buffer_size > 511) ? 511 : config->dma_buffer_size;
    chan_cfg.auto_clear = true;  // Auto clear DMA buffer on underflow
    
    esp_err_t ret = i2s_new_channel(&chan_cfg, &tx_chan, NULL);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to create I2S TX channel: %s", esp_err_to_name(ret));
        return ret;
    }
    
    // Configure I2S standard mode
    // In SLAVE mode, XU316 generates BCLK and WCLK, ESP32 receives them
    i2s_std_config_t std_cfg = {
        .clk_cfg = {
            .sample_rate_hz = config->sample_rate,
            .clk_src = I2S_CLK_SRC_DEFAULT,  // Clock source doesn't matter in slave mode
            .mclk_multiple = I2S_MCLK_MULTIPLE_256,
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
            .invert_flags = {
                .mclk_inv = false,
                .bclk_inv = false,
                .ws_inv = false,
            },
        },
    };
    
    // Configure slot for stereo/mono
    std_cfg.slot_cfg.slot_mode = (config->channels == 1) ? I2S_SLOT_MODE_MONO : I2S_SLOT_MODE_STEREO;
    std_cfg.slot_cfg.slot_mask = (config->channels == 1) ? I2S_STD_SLOT_LEFT : I2S_STD_SLOT_BOTH;
    
    ret = i2s_channel_init_std_mode(tx_chan, &std_cfg);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize I2S standard mode: %s", esp_err_to_name(ret));
        i2s_del_channel(tx_chan);
        tx_chan = NULL;
        return ret;
    }
    
    // Save configuration
    memcpy(&current_config, config, sizeof(i2s_output_config_t));
    is_initialized = true;
    is_started = false;
    
    ESP_LOGI(TAG, "I2S TX channel initialized successfully");
    return ESP_OK;
}

esp_err_t i2s_output_deinit(void) {
    if (!is_initialized) {
        ESP_LOGW(TAG, "Not initialized");
        return ESP_ERR_INVALID_STATE;
    }
    
    // Stop if running
    if (is_started) {
        i2s_output_stop();
    }
    
    // Delete channel
    esp_err_t ret = i2s_del_channel(tx_chan);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to delete I2S channel: %s", esp_err_to_name(ret));
        return ret;
    }
    
    tx_chan = NULL;
    is_initialized = false;
    is_started = false;
    
    ESP_LOGI(TAG, "I2S TX channel deinitialized");
    return ESP_OK;
}

esp_err_t i2s_output_start(void) {
    if (!is_initialized) {
        ESP_LOGE(TAG, "Not initialized");
        return ESP_ERR_INVALID_STATE;
    }
    
    if (is_started) {
        ESP_LOGW(TAG, "Already started");
        return ESP_OK;
    }
    
    esp_err_t ret = i2s_channel_enable(tx_chan);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to enable I2S channel: %s", esp_err_to_name(ret));
        return ret;
    }
    
    is_started = true;
    ESP_LOGI(TAG, "I2S TX channel started");
    return ESP_OK;
}

esp_err_t i2s_output_stop(void) {
    if (!is_initialized) {
        ESP_LOGE(TAG, "Not initialized");
        return ESP_ERR_INVALID_STATE;
    }
    
    if (!is_started) {
        ESP_LOGW(TAG, "Already stopped");
        return ESP_OK;
    }
    
    esp_err_t ret = i2s_channel_disable(tx_chan);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to disable I2S channel: %s", esp_err_to_name(ret));
        return ret;
    }
    
    is_started = false;
    ESP_LOGI(TAG, "I2S TX channel stopped");
    return ESP_OK;
}

esp_err_t i2s_output_write(const void *data, size_t size, size_t *bytes_written, uint32_t timeout_ms) {
    if (data == NULL || size == 0) {
        ESP_LOGE(TAG, "Invalid arguments");
        return ESP_ERR_INVALID_ARG;
    }
    
    if (!is_initialized) {
        ESP_LOGE(TAG, "Not initialized");
        return ESP_ERR_INVALID_STATE;
    }
    
    if (!is_started) {
        ESP_LOGE(TAG, "Not started");
        return ESP_ERR_INVALID_STATE;
    }
    
    size_t written = 0;
    esp_err_t ret = i2s_channel_write(tx_chan, data, size, &written, 
                                      timeout_ms == portMAX_DELAY ? portMAX_DELAY : pdMS_TO_TICKS(timeout_ms));
    
    if (bytes_written != NULL) {
        *bytes_written = written;
    }
    
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to write to I2S: %s (wrote %d/%d bytes)", 
                 esp_err_to_name(ret), written, size);
        return ret;
    }
    
    return ESP_OK;
}

esp_err_t i2s_output_clear_buffer(void) {
    if (!is_initialized) {
        ESP_LOGE(TAG, "Not initialized");
        return ESP_ERR_INVALID_STATE;
    }
    
    // Stop and restart to clear buffers
    bool was_started = is_started;
    
    if (was_started) {
        i2s_output_stop();
    }
    
    if (was_started) {
        i2s_output_start();
    }
    
    ESP_LOGI(TAG, "I2S TX buffers cleared");
    return ESP_OK;
}

bool i2s_output_is_active(void) {
    return is_initialized && is_started;
}

esp_err_t i2s_output_get_config(i2s_output_config_t *config) {
    if (config == NULL) {
        ESP_LOGE(TAG, "Config is NULL");
        return ESP_ERR_INVALID_ARG;
    }
    
    if (!is_initialized) {
        ESP_LOGE(TAG, "Not initialized");
        return ESP_ERR_INVALID_STATE;
    }
    
    memcpy(config, &current_config, sizeof(i2s_output_config_t));
    return ESP_OK;
}

esp_err_t i2s_output_set_sample_rate(uint32_t sample_rate) {
    if (!is_initialized) {
        ESP_LOGE(TAG, "Not initialized");
        return ESP_ERR_INVALID_STATE;
    }
    
    if (sample_rate == 0) {
        ESP_LOGE(TAG, "Invalid sample rate");
        return ESP_ERR_INVALID_ARG;
    }
    
    // Note: In slave mode, sample rate is determined by XU316's clock
    ESP_LOGW(TAG, "Sample rate change requested, but XU316 controls the clock in slave mode");
    
    i2s_std_clk_config_t clk_cfg = {
        .sample_rate_hz = sample_rate,
        .clk_src = I2S_CLK_SRC_DEFAULT,
        .mclk_multiple = I2S_MCLK_MULTIPLE_256,
    };
    
    esp_err_t ret = i2s_channel_reconfig_std_clock(tx_chan, &clk_cfg);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to set sample rate: %s", esp_err_to_name(ret));
        return ret;
    }
    
    current_config.sample_rate = sample_rate;
    ESP_LOGI(TAG, "Sample rate set to %lu Hz", sample_rate);
    return ESP_OK;
}
