/**
 * @file filesystem_manager.h
 * @brief SPIFFS filesystem management for audio files
 */

#ifndef FILESYSTEM_MANAGER_H
#define FILESYSTEM_MANAGER_H

#include "esp_err.h"
#include <stddef.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Initialize SPIFFS filesystem
 * 
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t filesystem_init(void);

/**
 * @brief Deinitialize SPIFFS filesystem
 * 
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t filesystem_deinit(void);

/**
 * @brief Check if a file exists in SPIFFS
 * 
 * @param filepath Path to the file (e.g., "/spiffs/audio.wav")
 * @return true if file exists, false otherwise
 */
bool filesystem_file_exists(const char *filepath);

/**
 * @brief Get file size
 * 
 * @param filepath Path to the file
 * @return File size in bytes, or -1 on error
 */
long filesystem_get_file_size(const char *filepath);

/**
 * @brief Read entire file into buffer
 * 
 * @param filepath Path to the file
 * @param buffer Buffer to store file contents (must be pre-allocated)
 * @param buffer_size Size of the buffer
 * @return Number of bytes read, or -1 on error
 */
int filesystem_read_file(const char *filepath, uint8_t *buffer, size_t buffer_size);

/**
 * @brief Write data to file
 * 
 * @param filepath Path to the file
 * @param data Data to write
 * @param size Size of data in bytes
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t filesystem_write_file(const char *filepath, const uint8_t *data, size_t size);

/**
 * @brief Delete a file from SPIFFS
 * 
 * @param filepath Path to the file
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t filesystem_delete_file(const char *filepath);

/**
 * @brief Get SPIFFS usage information
 * 
 * @param total_bytes Pointer to store total bytes (can be NULL)
 * @param used_bytes Pointer to store used bytes (can be NULL)
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t filesystem_get_usage(size_t *total_bytes, size_t *used_bytes);

/**
 * @brief List all files in SPIFFS
 * 
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t filesystem_list_files(void);

#ifdef __cplusplus
}
#endif

#endif // FILESYSTEM_MANAGER_H
