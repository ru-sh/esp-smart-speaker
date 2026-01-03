/**
 * @file xu316_driver.h
 * @brief XMOS XU316 Audio Processor Driver
 * 
 * Controls the XU316 DSP for microphone processing and audio input
 */

#ifndef XU316_DRIVER_H
#define XU316_DRIVER_H

#include "esp_err.h"
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief XU316 firmware version structure
 */
typedef struct {
    uint8_t major;
    uint8_t minor;
    uint8_t patch;
} xu316_version_t;

/**
 * @brief XU316 pipeline stages for audio processing
 */
typedef enum {
    XU316_PIPELINE_STAGE_PASSTHROUGH = 0x00,  // Passthrough mode (no processing)
    XU316_PIPELINE_STAGE_AEC = 0x01,          // Acoustic Echo Cancellation
    XU316_PIPELINE_STAGE_IC = 0x02,           // Interference Cancellation
    XU316_PIPELINE_STAGE_NS = 0x03,           // Noise Suppression
    XU316_PIPELINE_STAGE_AGC = 0x04,          // Automatic Gain Control
} xu316_pipeline_stage_t;

/**
 * @brief XU316 microphone channels
 *
 * XU316 firmware v1.1.0 optimizes channels for different purposes:
 * - Channel 0: ASR (Automatic Speech Recognition) pipeline
 * - Channel 1: Micro Wake Word detection pipeline
 *
 * Both channels run at 48kHz sample rate.
 */
typedef enum {
    XU316_CHANNEL_0 = 0,  // ASR-optimized channel
    XU316_CHANNEL_1 = 1,  // Wake word-optimized channel
} xu316_channel_t;

/**
 * @brief Initialize XU316 audio processor
 *
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t xu316_init(void);

/**
 * @brief Perform a soft reset of the XU316
 * 
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t xu316_soft_reset(void);

/**
 * @brief Dump XU316 configuration and status to log
 */
void xu316_dump_config(void);

/**
 * @brief Deinitialize XU316 audio processor
 * 
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t xu316_deinit(void);

/**
 * @brief Set microphone mute state
 * 
 * @param mute true to mute, false to unmute
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t xu316_set_mute(bool mute);

/**
 * @brief Get microphone mute state
 * 
 * @param mute Pointer to store mute state
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t xu316_get_mute(bool *mute);

/**
 * @brief Get Voice Noise Reduction (VNR) value
 * 
 * @param vnr_value Pointer to store VNR value (0-100)
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t xu316_get_vnr(uint8_t *vnr_value);

/**
 * @brief Get firmware version
 * 
 * @param version Pointer to store version information
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t xu316_get_version(xu316_version_t *version);

/**
 * @brief Set pipeline stage for a microphone channel
 *
 * @param channel Microphone channel (0 or 1)
 * @param stage Pipeline stage to set
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t xu316_set_pipeline_stage(xu316_channel_t channel, xu316_pipeline_stage_t stage);

/**
 * @brief Get pipeline stage for a microphone channel
 *
 * @param channel Microphone channel (0 or 1)
 * @param stage Pointer to store pipeline stage
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t xu316_get_pipeline_stage(xu316_channel_t channel, xu316_pipeline_stage_t *stage);

/**
 * @brief Enable I2S playback mode (XU316 generates clocks and passes through ESP32 audio)
 *
 * @param enable true to enable playback, false to disable
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t xu316_enable_playback(bool enable);

/**
 * @brief Enable/Disable Power Amplifier (PA) on ReSpeaker Lite
 * 
 * Controls the AUDIO_PA_EN pin via XU316 (RESID 241, CMD 0x10)
 * 
 * @param enable true to enable PA (High), false to disable (Low)
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t xu316_enable_pa(bool enable);

/**
 * @brief Read XU316 register (generic)
 * 
 * @param resid Resource ID
 * @param cmd Command byte
 * @param data Buffer to store read data
 * @param len Number of bytes to read
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t xu316_read_bytes(uint8_t resid, uint8_t cmd, uint8_t *data, uint8_t len);

/**
 * @brief Write XU316 register (generic)
 * 
 * @param resid Resource ID
 * @param cmd Command byte
 * @param data Data to write
 * @param len Number of bytes to write
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t xu316_write_bytes(uint8_t resid, uint8_t cmd, const uint8_t *data, uint8_t len);

#ifdef __cplusplus
}
#endif

#endif // XU316_DRIVER_H
