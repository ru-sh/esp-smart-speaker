/**
 * @file i2s_output.h
 * @brief I2S TX operations for audio playback to AIC3204 codec
 * 
 * This module manages the I2S TX channel for audio playback.
 * The ESP32-S3 operates as I2S SLAVE with XU316 providing clocks.
 */

#ifndef I2S_OUTPUT_H
#define I2S_OUTPUT_H

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
#include "driver/i2s_std.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief I2S output configuration structure
 */
typedef struct {
    uint32_t sample_rate;       // Sample rate in Hz (e.g., 16000)
    uint8_t bits_per_sample;    // Bits per sample (16, 24, 32)
    uint8_t channels;           // Number of channels (1=Mono, 2=Stereo)
    size_t dma_buffer_count;    // Number of DMA buffers
    size_t dma_buffer_size;     // Size of each DMA buffer in frames
} i2s_output_config_t;

/**
 * @brief Default I2S output configuration
 */
#define I2S_OUTPUT_DEFAULT_CONFIG() {           \
    .sample_rate = 16000,                       \
    .bits_per_sample = 32,                      \
    .channels = 2,                              \
    .dma_buffer_count = 6,                      \
    .dma_buffer_size = 512,                     \
}

/**
 * @brief Initialize I2S TX channel for audio output
 * 
 * Configures I2S in slave mode with external clock from XU316.
 * 
 * @param[in] config Pointer to I2S configuration structure
 * 
 * @return
 *     - ESP_OK on success
 *     - ESP_ERR_INVALID_ARG if config is NULL
 *     - ESP_ERR_NO_MEM if memory allocation fails
 *     - ESP_FAIL if I2S initialization fails
 */
esp_err_t i2s_output_init(const i2s_output_config_t *config);

/**
 * @brief Deinitialize I2S TX channel
 * 
 * @return
 *     - ESP_OK on success
 *     - ESP_FAIL if deinitialization fails
 */
esp_err_t i2s_output_deinit(void);

/**
 * @brief Start I2S TX channel
 * 
 * @return
 *     - ESP_OK on success
 *     - ESP_ERR_INVALID_STATE if not initialized
 *     - ESP_FAIL if start fails
 */
esp_err_t i2s_output_start(void);

/**
 * @brief Stop I2S TX channel
 * 
 * @return
 *     - ESP_OK on success
 *     - ESP_ERR_INVALID_STATE if not initialized
 *     - ESP_FAIL if stop fails
 */
esp_err_t i2s_output_stop(void);

/**
 * @brief Write audio data to I2S TX channel
 * 
 * This function blocks until all data is written or timeout occurs.
 * 
 * @param[in] data Pointer to audio data buffer
 * @param[in] size Size of data in bytes
 * @param[out] bytes_written Pointer to store actual bytes written (can be NULL)
 * @param[in] timeout_ms Timeout in milliseconds (portMAX_DELAY for no timeout)
 * 
 * @return
 *     - ESP_OK on success
 *     - ESP_ERR_INVALID_ARG if data is NULL or size is 0
 *     - ESP_ERR_INVALID_STATE if not initialized or not started
 *     - ESP_ERR_TIMEOUT if timeout occurs
 */
esp_err_t i2s_output_write(const void *data, size_t size, size_t *bytes_written, uint32_t timeout_ms);

/**
 * @brief Clear I2S TX DMA buffers
 * 
 * Useful for stopping playback immediately without draining buffers.
 * 
 * @return
 *     - ESP_OK on success
 *     - ESP_ERR_INVALID_STATE if not initialized
 */
esp_err_t i2s_output_clear_buffer(void);

/**
 * @brief Check if I2S TX is currently active
 * 
 * @return
 *     - true if I2S TX is started
 *     - false if I2S TX is stopped or not initialized
 */
bool i2s_output_is_active(void);

/**
 * @brief Get current I2S TX configuration
 * 
 * @param[out] config Pointer to store current configuration
 * 
 * @return
 *     - ESP_OK on success
 *     - ESP_ERR_INVALID_ARG if config is NULL
 *     - ESP_ERR_INVALID_STATE if not initialized
 */
esp_err_t i2s_output_get_config(i2s_output_config_t *config);

/**
 * @brief Set I2S TX sample rate
 * 
 * Note: This may not work properly in slave mode as clock is external.
 * 
 * @param[in] sample_rate New sample rate in Hz
 * 
 * @return
 *     - ESP_OK on success
 *     - ESP_ERR_INVALID_STATE if not initialized
 *     - ESP_ERR_INVALID_ARG if sample rate is invalid
 */
esp_err_t i2s_output_set_sample_rate(uint32_t sample_rate);

#ifdef __cplusplus
}
#endif

#endif // I2S_OUTPUT_H
