/**
 * @file aic3204_driver.c
 * @brief TLV320AIC3204 Audio Codec Driver Implementation
 */

#include "aic3204_driver.h"
#include "i2c_manager.h"
#include "board_config.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "aic3204";
static uint8_t current_volume = AIC3204_VOL_DEFAULT;
static bool codec_initialized = false;

// AIC3204 Register Pages
#define AIC3204_PAGE_0          0x00
#define AIC3204_PAGE_1          0x01

// Page 0 Registers
#define AIC3204_PAGE_SELECT     0x00
#define AIC3204_RESET           0x01
#define AIC3204_CLK_MUX         0x04
#define AIC3204_PLL_P_R         0x05
#define AIC3204_PLL_J           0x06
#define AIC3204_PLL_D_MSB       0x07
#define AIC3204_PLL_D_LSB       0x08
#define AIC3204_NDAC            0x0B
#define AIC3204_MDAC            0x0C
#define AIC3204_DOSR_MSB        0x0D
#define AIC3204_DOSR_LSB        0x0E
#define AIC3204_CODEC_IF        0x1B
#define AIC3204_DATA_OFFSET     0x1C
#define AIC3204_INTERFACE_CTRL  0x1D

// Page 1 Registers
#define AIC3204_PWR_CTRL        0x01
#define AIC3204_LDO_CTRL        0x02
#define AIC3204_PLAYBACK_CFG    0x03
#define AIC3204_CM_CTRL         0x08
#define AIC3204_HPL_ROUTE       0x0C
#define AIC3204_HPR_ROUTE       0x0D
#define AIC3204_LOL_ROUTE       0x0E
#define AIC3204_LOR_ROUTE       0x0F
#define AIC3204_HPL_GAIN        0x10
#define AIC3204_HPR_GAIN        0x11
#define AIC3204_LOL_GAIN        0x12
#define AIC3204_LOR_GAIN        0x13
#define AIC3204_HP_DRIVER       0x1F
#define AIC3204_SPK_AMP         0x20
#define AIC3204_OUT_PWR_CTRL    0x09

esp_err_t aic3204_write_register(uint8_t page, uint8_t reg, uint8_t value) {
    esp_err_t ret;
    
    // Select page
    ret = i2c_write_byte(AIC3204_I2C_ADDR, AIC3204_PAGE_SELECT, page);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to select page %d", page);
        return ret;
    }
    
    // Write register
    ret = i2c_write_byte(AIC3204_I2C_ADDR, reg, value);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to write register 0x%02X on page %d", reg, page);
        return ret;
    }
    
    return ESP_OK;
}

esp_err_t aic3204_read_register(uint8_t page, uint8_t reg, uint8_t *value) {
    if (value == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    
    esp_err_t ret;
    
    // Select page
    ret = i2c_write_byte(AIC3204_I2C_ADDR, AIC3204_PAGE_SELECT, page);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to select page %d", page);
        return ret;
    }
    
    // Read register
    ret = i2c_read_byte(AIC3204_I2C_ADDR, reg, value);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to read register 0x%02X on page %d", reg, page);
        return ret;
    }
    
    return ESP_OK;
}

esp_err_t aic3204_reset(void) {
    ESP_LOGI(TAG, "Resetting AIC3204");
    
    // Software reset
    esp_err_t ret = aic3204_write_register(AIC3204_PAGE_0, AIC3204_RESET, 0x01);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to reset codec");
        return ret;
    }
    
    vTaskDelay(pdMS_TO_TICKS(10));  // Wait for reset
    return ESP_OK;
}

esp_err_t aic3204_init(void) {
    if (codec_initialized) {
        ESP_LOGW(TAG, "AIC3204 already initialized");
        return ESP_OK;
    }
    
    ESP_LOGI(TAG, "Initializing AIC3204 codec");
    
    esp_err_t ret;
    
    // Reset codec
    ret = aic3204_reset();
    if (ret != ESP_OK) {
        return ret;
    }
    
    // Page 0: Clock and interface configuration
    // Configure codec as slave - receive BCLK and WCLK from XU316
    ret = aic3204_write_register(AIC3204_PAGE_0, AIC3204_CLK_MUX, 0x03);  // CODEC_CLKIN = BCLK
    if (ret != ESP_OK) return ret;
    
    // Configure NDAC and MDAC for proper clock division
    ret = aic3204_write_register(AIC3204_PAGE_0, AIC3204_NDAC, 0x81);  // NDAC = 1, powered on
    if (ret != ESP_OK) return ret;
    
    ret = aic3204_write_register(AIC3204_PAGE_0, AIC3204_MDAC, 0x82);  // MDAC = 2, powered on
    if (ret != ESP_OK) return ret;
    
    // Configure DOSR (DAC Oversampling Rate) = 128
    ret = aic3204_write_register(AIC3204_PAGE_0, AIC3204_DOSR_MSB, 0x00);
    if (ret != ESP_OK) return ret;
    
    ret = aic3204_write_register(AIC3204_PAGE_0, AIC3204_DOSR_LSB, 0x80);  // DOSR = 128
    if (ret != ESP_OK) return ret;
    
    // Configure audio interface (I2S, 32-bit to match ESP32 output, slave mode)
    ret = aic3204_write_register(AIC3204_PAGE_0, AIC3204_CODEC_IF, 0x30);  // I2S mode, 32-bit, slave
    if (ret != ESP_OK) return ret;
    
    ret = aic3204_write_register(AIC3204_PAGE_0, AIC3204_DATA_OFFSET, 0x00);  // No offset
    if (ret != ESP_OK) return ret;
    
    // Set BCLK and WCLK as inputs (slave mode)
    ret = aic3204_write_register(AIC3204_PAGE_0, AIC3204_INTERFACE_CTRL, 0x00);  // BCLK, WCLK inputs
    if (ret != ESP_OK) return ret;
    
    // Processing block selection - PRB_P1 (basic processing)
    ret = aic3204_write_register(AIC3204_PAGE_0, 0x3C, 0x01);  // DAC signal processing block PRB_P1
    if (ret != ESP_OK) return ret;
    
    // Page 1: Power and routing configuration
    ret = aic3204_write_register(AIC3204_PAGE_1, AIC3204_PWR_CTRL, 0x08);  // Disable weak connection
    if (ret != ESP_OK) return ret;
    
    ret = aic3204_write_register(AIC3204_PAGE_1, AIC3204_LDO_CTRL, 0x01);  // LDO output 1.72V
    if (ret != ESP_OK) return ret;
    
    ret = aic3204_write_register(AIC3204_PAGE_1, AIC3204_PLAYBACK_CFG, 0x00);  // Default playback
    if (ret != ESP_OK) return ret;
    
    // Configure common mode voltage
    ret = aic3204_write_register(AIC3204_PAGE_1, AIC3204_CM_CTRL, 0x40);  // Full chip common mode = 0.9V
    if (ret != ESP_OK) return ret;
    
    // Route DAC to outputs (DAC_L -> HPL, DAC_R -> HPR)
    ret = aic3204_write_register(AIC3204_PAGE_1, AIC3204_HPL_ROUTE, 0x08);  // DAC_L routed to HPL
    if (ret != ESP_OK) return ret;
    
    ret = aic3204_write_register(AIC3204_PAGE_1, AIC3204_HPR_ROUTE, 0x08);  // DAC_R routed to HPR
    if (ret != ESP_OK) return ret;
    
    // Route DAC to line outputs as well
    ret = aic3204_write_register(AIC3204_PAGE_1, AIC3204_LOL_ROUTE, 0x08);  // DAC_L routed to LOL
    if (ret != ESP_OK) return ret;
    
    ret = aic3204_write_register(AIC3204_PAGE_1, AIC3204_LOR_ROUTE, 0x08);  // DAC_R routed to LOR
    if (ret != ESP_OK) return ret;
    
    // Set initial volume
    ret = aic3204_set_volume(AIC3204_VOL_DEFAULT);
    if (ret != ESP_OK) return ret;
    
    // Configure default audio output: Speaker enabled, Headphone disabled
    ESP_LOGI(TAG, "Setting default output: Speaker (JST) enabled, Headphone (3.5mm) disabled");

    // Disable HP driver (headphone output on 3.5mm jack) by default
    ret = aic3204_write_register(AIC3204_PAGE_1, AIC3204_HPL_GAIN, 0x40);  // Muted/disabled
    if (ret != ESP_OK) return ret;

    ret = aic3204_write_register(AIC3204_PAGE_1, AIC3204_HPR_GAIN, 0x40);  // Muted/disabled
    if (ret != ESP_OK) return ret;

    // Enable Line-out driver (speaker output on JST connector) by default
    ret = aic3204_write_register(AIC3204_PAGE_1, AIC3204_LOL_GAIN, 0x00);  // 0dB gain, unmuted
    if (ret != ESP_OK) return ret;

    ret = aic3204_write_register(AIC3204_PAGE_1, AIC3204_LOR_GAIN, 0x00);  // 0dB gain, unmuted
    if (ret != ESP_OK) return ret;
    
    // Power up HP and Line-out drivers
    // Register 0x09: Bit 3=LOL, Bit 2=LOR, Bit 1=HPL, Bit 0=HPR
    ret = aic3204_write_register(AIC3204_PAGE_1, AIC3204_OUT_PWR_CTRL, 0x0F); // Power up ALL
    if (ret != ESP_OK) return ret;

    // Configure HPL/HPR short circuit protection/config
    ret = aic3204_write_register(AIC3204_PAGE_1, AIC3204_HP_DRIVER, 0xC6);
    if (ret != ESP_OK) return ret;
    
    // Small delay for analog settling
    vTaskDelay(pdMS_TO_TICKS(10));
    
    // Page 0: Power up and configure DAC
    ret = aic3204_write_register(AIC3204_PAGE_0, 0x3F, 0xD6);  // Power up DAC L/R with soft-step
    if (ret != ESP_OK) return ret;
    
    // Set DAC volume to 0dB
    ret = aic3204_write_register(AIC3204_PAGE_0, 0x41, 0x00);  // DAC L volume = 0dB
    if (ret != ESP_OK) return ret;
    
    ret = aic3204_write_register(AIC3204_PAGE_0, 0x42, 0x00);  // DAC R volume = 0dB
    if (ret != ESP_OK) return ret;
    
    // Unmute DAC
    ret = aic3204_write_register(AIC3204_PAGE_0, 0x40, 0x00);  // Unmute DAC L/R
    if (ret != ESP_OK) return ret;
    
    // Small delay for DAC to stabilize
    vTaskDelay(pdMS_TO_TICKS(50));
    
    codec_initialized = true;
    ESP_LOGI(TAG, "AIC3204 initialized successfully");
    
    return ESP_OK;
}

esp_err_t aic3204_deinit(void) {
    if (!codec_initialized) {
        ESP_LOGW(TAG, "AIC3204 not initialized");
        return ESP_OK;
    }
    
    // Power down codec
    esp_err_t ret = aic3204_set_power(false);
    codec_initialized = false;
    
    return ret;
}

esp_err_t aic3204_set_volume(uint8_t volume) {
    // Clamp volume to valid range (0x00 to 0x7F for DAC volume)
    // 0x00 = 0dB, 0x30 = -24dB, 0x7F = -63.5dB
    if (volume > 0x7F) {
        volume = 0x7F;
    }
    
    ESP_LOGI(TAG, "Setting volume to 0x%02X (DAC Attenuation)", volume);
    
    esp_err_t ret;
    
    // Set DAC Left/Right Digital Volume (Page 0, Reg 0x41/0x42)
    // These registers provide attenuation: 0x00 = 0dB, steps of 0.5dB
    ret = aic3204_write_register(AIC3204_PAGE_0, 0x41, volume);
    if (ret != ESP_OK) return ret;
    
    ret = aic3204_write_register(AIC3204_PAGE_0, 0x42, volume);
    if (ret != ESP_OK) return ret;
    
    current_volume = volume;
    return ESP_OK;
}

esp_err_t aic3204_get_volume(uint8_t *volume) {
    if (volume == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    
    if (!codec_initialized) {
        ESP_LOGE(TAG, "Codec not initialized");
        return ESP_ERR_INVALID_STATE;
    }
    
    *volume = current_volume;
    return ESP_OK;
}

esp_err_t aic3204_set_mute(bool mute) {
    ESP_LOGI(TAG, "%s output", mute ? "Muting" : "Unmuting");
    
    // Mute/unmute DAC
    uint8_t mute_val = mute ? 0x0C : 0x00;  // Bit 2 and 3 for L/R mute
    return aic3204_write_register(AIC3204_PAGE_0, 0x40, mute_val);
}

esp_err_t aic3204_set_power(bool power_up) {
    ESP_LOGI(TAG, "Power %s codec", power_up ? "up" : "down");

    if (power_up) {
        // Power up sequence already done in init
        return aic3204_init();
    } else {
        // Power down DAC
        esp_err_t ret = aic3204_write_register(AIC3204_PAGE_0, 0x3F, 0x00);
        if (ret != ESP_OK) return ret;

                // Power down HP and Line-out
                ret = aic3204_write_register(AIC3204_PAGE_1, AIC3204_OUT_PWR_CTRL, 0x00);
                if (ret != ESP_OK) return ret;
                
                // Power down Speaker Amp
                ret = aic3204_write_register(AIC3204_PAGE_1, AIC3204_SPK_AMP, 0x00);
                if (ret != ESP_OK) return ret;
                
        return ESP_OK;
    }
}

esp_err_t aic3204_enable_headphone_output(bool enable) {
    ESP_LOGI(TAG, "%s headphone output (3.5mm jack)", enable ? "Enabling" : "Disabling");

    // 1. Manage Power (Page 1, Reg 0x09)
    uint8_t pwr;
    esp_err_t ret = aic3204_read_register(AIC3204_PAGE_1, AIC3204_OUT_PWR_CTRL, &pwr);
    if (ret != ESP_OK) return ret;

    if (enable) {
        pwr |= 0x03; // Power up HPL (bit 1) and HPR (bit 0)
        
        // Ensure routing is set (DAC_L -> HPL, DAC_R -> HPR)
        ret = aic3204_write_register(AIC3204_PAGE_1, AIC3204_HPL_ROUTE, 0x08);
        if (ret != ESP_OK) return ret;
        ret = aic3204_write_register(AIC3204_PAGE_1, AIC3204_HPR_ROUTE, 0x08);
        if (ret != ESP_OK) return ret;
    } else {
        pwr &= ~0x03; // Power down HPL and HPR
    }
    
    ret = aic3204_write_register(AIC3204_PAGE_1, AIC3204_OUT_PWR_CTRL, pwr);
    if (ret != ESP_OK) return ret;

    // 2. Manage Mute/Gain (Page 1, Reg 0x10 and 0x11)
    // 0x00 = 0dB gain, enabled (unmuted)
    // 0x40 = Muted/disabled (bit 6 set)
    uint8_t value = enable ? 0x00 : 0x40;

    ret = aic3204_write_register(AIC3204_PAGE_1, AIC3204_HPL_GAIN, value);
    if (ret != ESP_OK) return ret;

    ret = aic3204_write_register(AIC3204_PAGE_1, AIC3204_HPR_GAIN, value);
    if (ret != ESP_OK) return ret;

    return ESP_OK;
}

esp_err_t aic3204_enable_speaker_output(bool enable) {
    ESP_LOGI(TAG, "%s speaker output (JST connector)", enable ? "Enabling" : "Disabling");

    // 1. Manage Power (Page 1, Reg 0x09)
    uint8_t pwr;
    esp_err_t ret = aic3204_read_register(AIC3204_PAGE_1, AIC3204_OUT_PWR_CTRL, &pwr);
    if (ret != ESP_OK) return ret;

    if (enable) {
        pwr |= 0x0C; // Power up LOL (bit 3) and LOR (bit 2)
        
        // Ensure routing is set (DAC_L -> LOL, DAC_R -> LOR)
        ret = aic3204_write_register(AIC3204_PAGE_1, AIC3204_LOL_ROUTE, 0x08);
        if (ret != ESP_OK) return ret;
        ret = aic3204_write_register(AIC3204_PAGE_1, AIC3204_LOR_ROUTE, 0x08);
        if (ret != ESP_OK) return ret;
    } else {
        pwr &= ~0x0C; // Power down LOL and LOR
    }
    
    ret = aic3204_write_register(AIC3204_PAGE_1, AIC3204_OUT_PWR_CTRL, pwr);
    if (ret != ESP_OK) return ret;

    // 2. Manage Mute/Gain (Page 1, Reg 0x12 and 0x13)
    // 0x00 = 0dB gain, enabled (unmuted)
    // 0x40 = Muted/disabled (bit 6 set)
    uint8_t value = enable ? 0x00 : 0x40;

    ret = aic3204_write_register(AIC3204_PAGE_1, AIC3204_LOL_GAIN, value);
    if (ret != ESP_OK) return ret;

    ret = aic3204_write_register(AIC3204_PAGE_1, AIC3204_LOR_GAIN, value);
    if (ret != ESP_OK) return ret;

    // 3. Manage Class-D Speaker Driver (Page 1, Reg 0x20)
    // Bit 1: Power (1=Up)
    ret = aic3204_write_register(AIC3204_PAGE_1, AIC3204_SPK_AMP, enable ? 0x02 : 0x00);
    if (ret != ESP_OK) return ret;

    return ESP_OK;
}
