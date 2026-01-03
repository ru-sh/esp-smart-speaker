/**
 * @file jack_detector.h
 * @brief 3.5mm Audio Jack Detection Module
 *
 * Monitors the MICDET pin to detect when headphones/external speakers
 * are plugged into the 3.5mm jack and automatically switches audio output.
 *
 * Hardware:
 * - MICDET pin is GND when jack is empty (no plug)
 * - MICDET pin is floating when jack is fully engaged (plugged in)
 */

#ifndef JACK_DETECTOR_H
#define JACK_DETECTOR_H

#include "esp_err.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Audio output path type
 */
typedef enum {
    AUDIO_OUTPUT_SPEAKER,    // JST speaker (LOL/LOR)
    AUDIO_OUTPUT_HEADPHONE   // 3.5mm jack (HPL/HPR)
} audio_output_t;

/**
 * @brief Jack detection event callback
 *
 * Called when jack insertion/removal is detected
 *
 * @param output Current audio output path
 * @param user_data User data passed during callback registration
 */
typedef void (*jack_detect_callback_t)(audio_output_t output, void *user_data);

/**
 * @brief Initialize jack detector
 *
 * Sets up GPIO monitoring for MICDET pin and configures interrupts
 *
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t jack_detector_init(void);

/**
 * @brief Deinitialize jack detector
 *
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t jack_detector_deinit(void);

/**
 * @brief Register callback for jack detection events
 *
 * @param callback Function to call when jack state changes
 * @param user_data User data to pass to callback
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t jack_detector_register_callback(jack_detect_callback_t callback, void *user_data);

/**
 * @brief Get current jack state
 *
 * @param is_plugged Pointer to store jack state (true = plugged in, false = not plugged)
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t jack_detector_get_state(bool *is_plugged);

/**
 * @brief Get current audio output path
 *
 * @param output Pointer to store current output path
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t jack_detector_get_output(audio_output_t *output);

/**
 * @brief Force audio output path (for testing)
 *
 * Manually sets the audio output path, bypassing automatic detection
 *
 * @param output Desired output path
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t jack_detector_set_output(audio_output_t output);

#ifdef __cplusplus
}
#endif

#endif // JACK_DETECTOR_H
