/**
 * @file xu316_driver.c
 * @brief XMOS XU316 Audio Processor Driver Implementation
 */

#include "xu316_driver.h"
#include "i2c_manager.h"
#include "board_config.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <string.h>

static const char *TAG = "xu316";
static bool xu316_initialized = false;

// XMOS Resource IDs
#define XU316_RESID_CONTROL     0xF0
#define XU316_RESID_AUDIO       0xF1

// XMOS Commands
#define XU316_CMD_VERSION       0xD8  // Get firmware version
#define XU316_CMD_REBOOT        0x59  // Soft reboot
#define XU316_CMD_MUTE          0x10  // Mute control
#define XU316_CMD_MUTE_STATUS   0x81  // Mute status (read-only?)
// Updated based on ESPhome/XMOS docs
#define XU316_CMD_VNR           0x00  // VNR value
#define XU316_CMD_PIPELINE_CH0  0x30  // Pipeline stage for channel 0
#define XU316_CMD_PIPELINE_CH1  0x40  // Pipeline stage for channel 1
#define XU316_CMD_PLAYBACK_EN   0x90  // Enable/disable playback mode
#define XU316_CMD_PA_EN         0x10  // Control AUDIO_PA_EN pin (on RESID 0xF1)

esp_err_t xu316_write_bytes(uint8_t resid, uint8_t cmd, const uint8_t *data, uint8_t len) {
    if (data == NULL && len > 0) {
        ESP_LOGE(TAG, "Invalid parameters");
        return ESP_ERR_INVALID_ARG;
    }

    // XMOS I2C protocol: [resid][cmd][len][data...]
    uint8_t buffer[256];
    buffer[0] = resid;
    buffer[1] = cmd;
    buffer[2] = len;
    
    if (len > 0) {
        memcpy(&buffer[3], data, len);
    }
    
    return i2c_manager_write(XU316_I2C_ADDR, buffer, len + 3);
}

esp_err_t xu316_read_bytes(uint8_t resid, uint8_t cmd, uint8_t *data, uint8_t len) {
    if (data == NULL || len == 0) {
        ESP_LOGE(TAG, "Invalid parameters");
        return ESP_ERR_INVALID_ARG;
    }

    // XMOS I2C protocol: Write [resid][cmd|0x80][len+1], then read [status][data...]
    uint8_t write_buf[3] = {resid, cmd | 0x80, len + 1};  // Set read bit
    
    esp_err_t ret = i2c_manager_write(XU316_I2C_ADDR, write_buf, 3);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to write read command (0x%02X)", cmd);
        return ret;
    }
    
    // Small delay for XU316 to prepare data
    vTaskDelay(pdMS_TO_TICKS(5));
    
    uint8_t read_buf[256];
    ret = i2c_manager_read(XU316_I2C_ADDR, read_buf, len + 1);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to read data");
        return ret;
    }
    
    // Copy data (skip status byte)
    memcpy(data, &read_buf[1], len);
    
    return ESP_OK;
}

void xu316_dump_config(void) {
    ESP_LOGI(TAG, "--- XU316 Register Dump ---");
    
    // 1. Version
    xu316_version_t ver = {0};
    if (xu316_get_version(&ver) == ESP_OK) {
        ESP_LOGI(TAG, "Version: %d.%d.%d", ver.major, ver.minor, ver.patch);
    } else {
        ESP_LOGE(TAG, "Failed to read Version");
    }
    
    // 2. Mute Status (Using 0x81 for now, as defined before)
    bool muted = false;
    if (xu316_get_mute(&muted) == ESP_OK) {
        ESP_LOGI(TAG, "Mute Status: %s", muted ? "MUTED" : "UNMUTED");
    } else {
        ESP_LOGE(TAG, "Failed to read Mute Status");
    }
    
    // 3. VNR (Using 0x00)
    uint8_t vnr = 0;
    if (xu316_read_bytes(XU316_RESID_AUDIO, XU316_CMD_VNR, &vnr, 1) == ESP_OK) {
        ESP_LOGI(TAG, "VNR Level: %d", vnr);
    } else {
        ESP_LOGE(TAG, "Failed to read VNR");
    }
    
    // 4. Pipeline Stages (Using 0x30/0x40)
    uint8_t stage0 = 0, stage1 = 0;
    if (xu316_read_bytes(XU316_RESID_AUDIO, XU316_CMD_PIPELINE_CH0, &stage0, 1) == ESP_OK) {
        ESP_LOGI(TAG, "Pipeline Ch0: 0x%02X", stage0);
    } else {
        ESP_LOGE(TAG, "Failed to read Pipeline Ch0");
    }
    
    if (xu316_read_bytes(XU316_RESID_AUDIO, XU316_CMD_PIPELINE_CH1, &stage1, 1) == ESP_OK) {
        ESP_LOGI(TAG, "Pipeline Ch1: 0x%02X", stage1);
    } else {
        ESP_LOGE(TAG, "Failed to read Pipeline Ch1");
    }
    
    ESP_LOGI(TAG, "---------------------------");
}

esp_err_t xu316_soft_reset(void) {
    ESP_LOGI(TAG, "Performing XU316 soft reset...");
    uint8_t dummy = 0;
    // Reboot command takes 1 byte argument (dummy/mode?) - ESPhome sends 1 byte 
    return xu316_write_bytes(XU316_RESID_CONTROL, XU316_CMD_REBOOT, &dummy, 1);
}

esp_err_t xu316_init(void) {
    if (xu316_initialized) {
        ESP_LOGW(TAG, "XU316 already initialized");
        return ESP_OK;
    }
    
    ESP_LOGI(TAG, "Initializing XU316 audio processor");
    
    // Read firmware version to verify communication
    xu316_version_t version;
    esp_err_t ret = xu316_get_version(&version);
    
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Failed to communicate with XU316, attempting soft reset...");
        xu316_soft_reset();
        vTaskDelay(pdMS_TO_TICKS(3000)); // Wait for reboot
        
        ret = xu316_get_version(&version);
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "Failed to communicate with XU316 after reset");
            return ret;
        }
    }
    
    ESP_LOGI(TAG, "XU316 Firmware: v%d.%d.%d", version.major, version.minor, version.patch);
    xu316_initialized = true;
    
    // Unmute by default
    ret = xu316_set_mute(false);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Failed to unmute XU316");
    }
    
    // Set pipeline stages to passthrough for both channels
    ret = xu316_set_pipeline_stage(XU316_CHANNEL_0, XU316_PIPELINE_STAGE_PASSTHROUGH);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Failed to set channel 0 pipeline stage");
    }
    
    ret = xu316_set_pipeline_stage(XU316_CHANNEL_1, XU316_PIPELINE_STAGE_PASSTHROUGH);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Failed to set channel 1 pipeline stage");
    }
    
    ESP_LOGI(TAG, "XU316 initialized successfully");
    return ESP_OK;
}

esp_err_t xu316_deinit(void) {
    if (!xu316_initialized) {
        ESP_LOGW(TAG, "XU316 not initialized");
        return ESP_OK;
    }
    
    // Mute before deinit
    xu316_set_mute(true);
    
    xu316_initialized = false;
    ESP_LOGI(TAG, "XU316 deinitialized");
    
    return ESP_OK;
}

esp_err_t xu316_set_mute(bool mute) {
    if (!xu316_initialized) {
        ESP_LOGE(TAG, "XU316 not initialized");
        return ESP_ERR_INVALID_STATE;
    }
    
    ESP_LOGI(TAG, "%s microphone", mute ? "Muting" : "Unmuting");
    
    // XMOS mute: 1=mute, 0=unmute
    uint8_t value = mute ? 1 : 0;
    
    return xu316_write_bytes(XU316_RESID_AUDIO, XU316_CMD_MUTE, &value, 1);
}

esp_err_t xu316_get_mute(bool *mute) {
    if (mute == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    
    if (!xu316_initialized) {
        ESP_LOGE(TAG, "XU316 not initialized");
        return ESP_ERR_INVALID_STATE;
    }
    
    uint8_t status;
    esp_err_t ret = xu316_read_bytes(XU316_RESID_AUDIO, XU316_CMD_MUTE_STATUS, &status, 1);
    if (ret != ESP_OK) {
        return ret;
    }
    
    // XMOS status: 1=muted, 0=unmuted
    *mute = (status == 1);
    
    return ESP_OK;
}

esp_err_t xu316_get_vnr(uint8_t *vnr_value) {
    if (vnr_value == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    
    if (!xu316_initialized) {
        ESP_LOGE(TAG, "XU316 not initialized");
        return ESP_ERR_INVALID_STATE;
    }
    
    return xu316_read_bytes(XU316_RESID_AUDIO, XU316_CMD_VNR, vnr_value, 1);
}

esp_err_t xu316_get_version(xu316_version_t *version) {
    if (version == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    
    uint8_t ver_data[3];
    esp_err_t ret = xu316_read_bytes(XU316_RESID_CONTROL, XU316_CMD_VERSION, ver_data, 3);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to read firmware version");
        return ret;
    }
    
    version->major = ver_data[0];
    version->minor = ver_data[1];
    version->patch = ver_data[2];
    
    return ESP_OK;
}

esp_err_t xu316_set_pipeline_stage(xu316_channel_t channel, xu316_pipeline_stage_t stage) {
    if (!xu316_initialized) {
        ESP_LOGE(TAG, "XU316 not initialized");
        return ESP_ERR_INVALID_STATE;
    }
    
    uint8_t cmd = (channel == XU316_CHANNEL_0) ? XU316_CMD_PIPELINE_CH0 : XU316_CMD_PIPELINE_CH1;
    uint8_t value = (uint8_t)stage;
    
    ESP_LOGI(TAG, "Setting channel %d pipeline stage to %d", channel, stage);
    
    return xu316_write_bytes(XU316_RESID_AUDIO, cmd, &value, 1);
}

esp_err_t xu316_get_pipeline_stage(xu316_channel_t channel, xu316_pipeline_stage_t *stage) {
    if (stage == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    
    if (!xu316_initialized) {
        ESP_LOGE(TAG, "XU316 not initialized");
        return ESP_ERR_INVALID_STATE;
    }
    
    uint8_t cmd = (channel == XU316_CHANNEL_0) ? XU316_CMD_PIPELINE_CH0 : XU316_CMD_PIPELINE_CH1;
    uint8_t value;
    
    esp_err_t ret = xu316_read_bytes(XU316_RESID_AUDIO, cmd, &value, 1);
    if (ret == ESP_OK) {
        *stage = (xu316_pipeline_stage_t)value;
    }
    
    return ret;
}

esp_err_t xu316_enable_playback(bool enable) {
    if (!xu316_initialized) {
        ESP_LOGE(TAG, "XU316 not initialized");
        return ESP_ERR_INVALID_STATE;
    }
    
    ESP_LOGI(TAG, "%s playback mode (I2S clock generation)", enable ? "Enabling" : "Disabling");
    
    // Value: 1=enable playback, 0=disable playback
    uint8_t value = enable ? 1 : 0;
    
    return xu316_write_bytes(XU316_RESID_AUDIO, XU316_CMD_PLAYBACK_EN, &value, 1);
}

esp_err_t xu316_enable_pa(bool enable) {
    if (!xu316_initialized) {
        ESP_LOGE(TAG, "XU316 not initialized");
        return ESP_ERR_INVALID_STATE;
    }
    
    ESP_LOGI(TAG, "%s Power Amplifier (PA)", enable ? "Enabling" : "Disabling");
    
    // Value: 1=High (Enable), 0=Low (Disable)
    uint8_t value = enable ? 1 : 0;
    
    return xu316_write_bytes(XU316_RESID_AUDIO, XU316_CMD_PA_EN, &value, 1);
}
