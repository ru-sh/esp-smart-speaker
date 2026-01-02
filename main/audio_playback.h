/**
 * @file audio_playback.h
 * @brief Audio playback management for WAV files from SPIFFS
 * 
 * This module provides high-level audio playback functionality,
 * integrating WAV decoding, I2S output, and filesystem operations.
 */

#ifndef AUDIO_PLAYBACK_H
#define AUDIO_PLAYBACK_H

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
#include "i2s_driver.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Audio playback state
 */
typedef enum {
    AUDIO_PLAYBACK_STATE_IDLE,      // Not playing
    AUDIO_PLAYBACK_STATE_PLAYING,   // Currently playing
    AUDIO_PLAYBACK_STATE_PAUSED,    // Paused
    AUDIO_PLAYBACK_STATE_RECORDING, // Recording
    AUDIO_PLAYBACK_STATE_ERROR      // Error state
} audio_playback_state_t;

/**
 * @brief Audio playback statistics
 */
typedef struct {
    uint32_t total_bytes_played;    // Total bytes written to I2S
    uint32_t playback_time_ms;      // Total playback time in milliseconds
    uint32_t buffer_underruns;      // Number of buffer underruns
    uint32_t files_played;          // Total files played
} audio_playback_stats_t;

/**
 * @brief Playback completion callback function type
 * 
 * @param[in] success True if playback completed successfully, false on error
 * @param[in] user_data User data passed during callback registration
 */
typedef void (*audio_playback_callback_t)(bool success, void *user_data);

/**
 * @brief Initialize audio playback subsystem
 * 
 * Initializes I2S driver and prepares for audio playback.
 * 
 * @return
 *     - ESP_OK on success
 *     - ESP_ERR_NO_MEM if memory allocation fails
 *     - ESP_FAIL if initialization fails
 */
esp_err_t audio_playback_init(void);

/**
 * @brief Deinitialize audio playback subsystem
 * 
 * @return
 *     - ESP_OK on success
 *     - ESP_FAIL if deinitialization fails
 */
esp_err_t audio_playback_deinit(void);

/**
 * @brief Play WAV file from SPIFFS
 * 
 * This function blocks until playback is complete or an error occurs.
 * 
 * @param[in] file_path Path to WAV file in SPIFFS (e.g., "/spiffs/audio.wav")
 * 
 * @return
 *     - ESP_OK on success
 *     - ESP_ERR_INVALID_ARG if file_path is NULL
 *     - ESP_ERR_NOT_FOUND if file doesn't exist
 *     - ESP_ERR_INVALID_STATE if already playing
 *     - ESP_ERR_NO_MEM if memory allocation fails
 *     - ESP_FAIL if playback fails
 */
esp_err_t audio_playback_play_file(const char *file_path);

/**
 * @brief Play WAV file from SPIFFS (non-blocking)
 * 
 * Starts playback in a separate task and returns immediately.
 * Use callback to get notified when playback completes.
 * 
 * @param[in] file_path Path to WAV file in SPIFFS
 * @param[in] callback Callback function to call on completion (can be NULL)
 * @param[in] user_data User data to pass to callback (can be NULL)
 * 
 * @return
 *     - ESP_OK on success
 *     - ESP_ERR_INVALID_ARG if file_path is NULL
 *     - ESP_ERR_NOT_FOUND if file doesn't exist
 *     - ESP_ERR_INVALID_STATE if already playing
 *     - ESP_ERR_NO_MEM if memory allocation or task creation fails
 */
esp_err_t audio_playback_play_file_async(const char *file_path, 
                                          audio_playback_callback_t callback,
                                          void *user_data);

/**
 * @brief Play audio data from memory buffer
 * 
 * Plays raw WAV file data from a memory buffer (blocking).
 * 
 * @param[in] wav_data Pointer to WAV file data (including header)
 * @param[in] data_size Size of WAV data in bytes
 * 
 * @return
 *     - ESP_OK on success
 *     - ESP_ERR_INVALID_ARG if wav_data is NULL or data_size is 0
 *     - ESP_ERR_INVALID_STATE if already playing
 *     - ESP_FAIL if playback fails
 */
esp_err_t audio_playback_play_buffer(const uint8_t *wav_data, size_t data_size);

/**
 * @brief Record audio to buffer (synchronous)
 * 
 * Records audio from I2S input to the provided buffer.
 * 
 * @param[out] buffer Buffer to store recorded audio
 * @param[in] buffer_size Size of the buffer in bytes
 * @param[in] duration_ms Duration to record in milliseconds
 * @param[out] bytes_recorded Actual bytes recorded
 * 
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t audio_record_sync(uint8_t *buffer, size_t buffer_size, uint32_t duration_ms, size_t *bytes_recorded);

/**
 * @brief Play raw audio buffer (synchronous)
 * 
 * Plays raw PCM audio data (no WAV header) from a memory buffer.
 * 
 * @param[in] buffer Buffer containing raw PCM audio
 * @param[in] buffer_size Size of the buffer in bytes
 * 
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t audio_playback_buffer_sync(const uint8_t *buffer, size_t buffer_size);

/**
 * @brief Stop current playback
 * 
 * Stops playback immediately and clears buffers.
 * 
 * @return
 *     - ESP_OK on success
 *     - ESP_ERR_INVALID_STATE if not playing
 */
esp_err_t audio_playback_stop(void);

/**
 * @brief Pause current playback
 * 
 * @return
 *     - ESP_OK on success
 *     - ESP_ERR_INVALID_STATE if not playing
 */
esp_err_t audio_playback_pause(void);

/**
 * @brief Resume paused playback
 * 
 * @return
 *     - ESP_OK on success
 *     - ESP_ERR_INVALID_STATE if not paused
 */
esp_err_t audio_playback_resume(void);

/**
 * @brief Get current playback state
 * 
 * @return Current playback state
 */
audio_playback_state_t audio_playback_get_state(void);

/**
 * @brief Check if audio is currently playing
 * 
 * @return
 *     - true if playing
 *     - false if not playing
 */
bool audio_playback_is_playing(void);

/**
 * @brief Get playback statistics
 * 
 * @param[out] stats Pointer to structure to store statistics
 * 
 * @return
 *     - ESP_OK on success
 *     - ESP_ERR_INVALID_ARG if stats is NULL
 */
esp_err_t audio_playback_get_stats(audio_playback_stats_t *stats);

/**
 * @brief Reset playback statistics
 */
void audio_playback_reset_stats(void);

/**
 * @brief Set volume level
 * 
 * This is a convenience function that calls aic3204_set_volume().
 * 
 * @param[in] volume Volume level (0x00 = loudest, 0x3F = quietest)
 * 
 * @return
 *     - ESP_OK on success
 *     - ESP_FAIL if volume setting fails
 */
esp_err_t audio_playback_set_volume(uint8_t volume);

#ifdef __cplusplus
}
#endif

#endif // AUDIO_PLAYBACK_H
