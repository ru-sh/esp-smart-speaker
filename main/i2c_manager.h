/**
 * @file i2c_manager.h
 * @brief I2C bus management for AIC3204 and XU316
 */

#ifndef I2C_MANAGER_H
#define I2C_MANAGER_H

#include "esp_err.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Initialize I2C master bus
 * 
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t i2c_manager_init(void);

/**
 * @brief Deinitialize I2C master bus
 * 
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t i2c_manager_deinit(void);

/**
 * @brief Write data to I2C device
 *
 * @param device_addr I2C device address (7-bit)
 * @param data Data buffer to write
 * @param len Length of data in bytes
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t i2c_manager_write(uint8_t device_addr, const uint8_t *data, size_t len);

/**
 * @brief Read data from I2C device
 *
 * @param device_addr I2C device address (7-bit)
 * @param data Buffer to store read data
 * @param len Number of bytes to read
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t i2c_manager_read(uint8_t device_addr, uint8_t *data, size_t len);

/**
 * @brief Write then read from I2C device (combined transaction)
 *
 * @param device_addr I2C device address (7-bit)
 * @param write_data Data to write
 * @param write_len Length of write data
 * @param read_data Buffer to store read data
 * @param read_len Number of bytes to read
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t i2c_manager_write_read(uint8_t device_addr,
                                 const uint8_t *write_data, size_t write_len,
                                 uint8_t *read_data, size_t read_len);

/**
 * @brief Write a single byte to a register
 * 
 * @param device_addr I2C device address (7-bit)
 * @param reg_addr Register address
 * @param data Data byte to write
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t i2c_write_byte(uint8_t device_addr, uint8_t reg_addr, uint8_t data);

/**
 * @brief Read a single byte from a register
 * 
 * @param device_addr I2C device address (7-bit)
 * @param reg_addr Register address
 * @param data Pointer to store read byte
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t i2c_read_byte(uint8_t device_addr, uint8_t reg_addr, uint8_t *data);

/**
 * @brief Scan I2C bus for devices
 * 
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t i2c_scan_bus(void);

#ifdef __cplusplus
}
#endif

#endif // I2C_MANAGER_H
