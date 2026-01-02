/**
 * @file i2s_driver.h
 * @brief I2S driver for audio playback (TX) and recording (RX)
 * 
 * This module manages the I2S channel for audio playback and recording.
 * The ESP32-S3 operates as I2S SLAVE with XU316 providing clocks.
 */

#ifndef I2S_DRIVER_H
#define I2S_DRIVER_H

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
#include "driver/i2s_std.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief I2S driver direction (using standard i2s_dir_t)
 */
#ifndef I2S_DIR_DUPLEX
#define I2S_DIR_DUPLEX (I2S_DIR_RX | I2S_DIR_TX)
#endif

/**
 * @brief I2S driver configuration structure
 */
typedef struct {
    uint32_t sample_rate;       // Sample rate in Hz (e.g., 16000)
    uint8_t bits_per_sample;    // Bits per sample (16, 24, 32)
    uint8_t channels;           // Number of channels (1=Mono, 2=Stereo)
    size_t dma_buffer_count;    // Number of DMA buffers
    size_t dma_buffer_size;     // Size of each DMA buffer in frames
    i2s_dir_t direction;        // I2S direction (I2S_DIR_TX, I2S_DIR_RX, or I2S_DIR_DUPLEX)
    i2s_role_t role;            // I2S role (I2S_ROLE_MASTER or I2S_ROLE_SLAVE)
} i2s_driver_config_t;

/**
 * @brief Default I2S driver configuration
 */
#define I2S_DRIVER_DEFAULT_CONFIG() {           \
    .sample_rate = 16000,                       \
    .bits_per_sample = 32,                      \
    .channels = 2,                              \
    .dma_buffer_count = 6,                      \
    .dma_buffer_size = 512,                     \
    .direction = I2S_DIR_DUPLEX,                \
    .role = I2S_ROLE_SLAVE,                     \
}

/**
 * @brief Initialize I2S driver (TX and RX)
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
esp_err_t i2s_driver_init(const i2s_driver_config_t *config);

/**
 * @brief Deinitialize I2S driver
 * 
 * @return
 *     - ESP_OK on success
 *     - ESP_FAIL if deinitialization fails
 */
esp_err_t i2s_driver_deinit(void);

/**
 * @brief Start I2S driver (TX and RX)
 * 
 * @return
 *     - ESP_OK on success
 *     - ESP_ERR_INVALID_STATE if not initialized
 *     - ESP_FAIL if start fails
 */
esp_err_t i2s_driver_start(void);

/**
 * @brief Stop I2S driver (TX and RX)
 * 
 * @return
 *     - ESP_OK on success
 *     - ESP_ERR_INVALID_STATE if not initialized
 *     - ESP_FAIL if stop fails
 */
esp_err_t i2s_driver_stop(void);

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
esp_err_t i2s_driver_write(const void *data, size_t size, size_t *bytes_written, uint32_t timeout_ms);

/**
 * @brief Read audio data from I2S RX channel
 * 
 * This function blocks until buffer is filled or timeout occurs.
 * 
 * @param[out] data Pointer to buffer to store read data
 * @param[in] size Size of buffer in bytes
 * @param[out] bytes_read Pointer to store actual bytes read (can be NULL)
 * @param[in] timeout_ms Timeout in milliseconds (portMAX_DELAY for no timeout)
 * 
 * @return
 *     - ESP_OK on success
 *     - ESP_ERR_INVALID_ARG if data is NULL or size is 0
 *     - ESP_ERR_INVALID_STATE if not initialized or not started
 *     - ESP_ERR_TIMEOUT if timeout occurs
 */
esp_err_t i2s_driver_read(void *data, size_t size, size_t *bytes_read, uint32_t timeout_ms);

/**
 * @brief Clear I2S DMA buffers
 * 
 * Useful for stopping playback/recording immediately without draining buffers.
 * 
 * @return
 *     - ESP_OK on success
 *     - ESP_ERR_INVALID_STATE if not initialized
 */
esp_err_t i2s_driver_clear_buffer(void);

/**
 * @brief Check if I2S driver is currently active
 * 
 * @return
 *     - true if I2S driver is started
 *     - false if I2S driver is stopped or not initialized
 */
bool i2s_driver_is_active(void);

/**
 * @brief Get current I2S driver configuration
 * 
 * @param[out] config Pointer to store current configuration
 * 
 * @return
 *     - ESP_OK on success
 *     - ESP_ERR_INVALID_ARG if config is NULL
 *     - ESP_ERR_INVALID_STATE if not initialized
 */
esp_err_t i2s_driver_get_config(i2s_driver_config_t *config);

#ifdef __cplusplus
}
#endif

#endif // I2S_DRIVER_H
