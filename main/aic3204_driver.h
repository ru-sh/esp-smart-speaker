/**
 * @file aic3204_driver.h
 * @brief TLV320AIC3204 Audio Codec Driver
 * 
 * Controls the AIC3204 codec for audio playback through speakers/headphones
 */

#ifndef AIC3204_DRIVER_H
#define AIC3204_DRIVER_H

#include "esp_err.h"
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Initialize AIC3204 codec
 * 
 * Configures the codec for audio playback
 * 
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t aic3204_init(void);

/**
 * @brief Deinitialize AIC3204 codec
 * 
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t aic3204_deinit(void);

/**
 * @brief Set output volume
 * 
 * @param volume Volume level (0x00 = loudest, 0x3F = quietest)
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t aic3204_set_volume(uint8_t volume);

/**
 * @brief Get current volume level
 * 
 * @param volume Pointer to store current volume
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t aic3204_get_volume(uint8_t *volume);

/**
 * @brief Mute/unmute output
 * 
 * @param mute true to mute, false to unmute
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t aic3204_set_mute(bool mute);

/**
 * @brief Power up/down the codec
 * 
 * @param power_up true to power up, false to power down
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t aic3204_set_power(bool power_up);

/**
 * @brief Read codec register
 * 
 * @param page Register page
 * @param reg Register address
 * @param value Pointer to store register value
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t aic3204_read_register(uint8_t page, uint8_t reg, uint8_t *value);

/**
 * @brief Write codec register
 * 
 * @param page Register page
 * @param reg Register address
 * @param value Value to write
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t aic3204_write_register(uint8_t page, uint8_t reg, uint8_t value);

/**
 * @brief Reset codec to default state
 *
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t aic3204_reset(void);

/**
 * @brief Enable/disable headphone output (3.5mm jack)
 *
 * Controls HPL (Headphone Left) and HPR (Headphone Right) drivers
 *
 * @param enable true to enable headphone output, false to disable
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t aic3204_enable_headphone_output(bool enable);

/**
 * @brief Enable/disable speaker output (JST connector)
 *
 * Controls LOL (Line Out Left) and LOR (Line Out Right) drivers
 *
 * @param enable true to enable speaker output, false to disable
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t aic3204_enable_speaker_output(bool enable);

#ifdef __cplusplus
}
#endif

#endif // AIC3204_DRIVER_H
