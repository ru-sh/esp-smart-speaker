/**
 * @file button_handler.h
 * @brief User button handler with debouncing and long press detection
 */

#ifndef BUTTON_HANDLER_H
#define BUTTON_HANDLER_H

#include "esp_err.h"
#include "driver/gpio.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Button event types
 */
typedef enum {
    BUTTON_EVENT_NONE = 0,
    BUTTON_EVENT_SHORT_PRESS,
    BUTTON_EVENT_LONG_PRESS,
    BUTTON_EVENT_RELEASED
} button_event_t;

/**
 * @brief Button event callback function type
 * 
 * @param event Button event type
 */
typedef void (*button_callback_t)(button_event_t event);

/**
 * @brief Initialize button handler
 * 
 * @param gpio_num GPIO number for the button
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t button_handler_init(gpio_num_t gpio_num);

/**
 * @brief Deinitialize button handler
 * 
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t button_handler_deinit(void);

/**
 * @brief Register callback for button events
 * 
 * @param callback Callback function to be called on button events
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t button_register_callback(button_callback_t callback);

/**
 * @brief Get current button state
 * 
 * @return true if button is pressed, false otherwise
 */
bool button_is_pressed(void);

/**
 * @brief Poll for button events (call periodically if not using callbacks)
 * 
 * @return Button event type
 */
button_event_t button_poll(void);

#ifdef __cplusplus
}
#endif

#endif // BUTTON_HANDLER_H
