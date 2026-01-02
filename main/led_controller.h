/**
 * @file led_controller.h
 * @brief WS2812 RGB LED controller for status indication
 */

#ifndef LED_CONTROLLER_H
#define LED_CONTROLLER_H

#include "esp_err.h"
#include "driver/gpio.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Initialize LED controller
 * 
 * @param gpio_pin GPIO number for the LED data line
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t led_controller_init(gpio_num_t gpio_pin);

/**
 * @brief Deinitialize LED controller
 * 
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t led_controller_deinit(void);

/**
 * @brief Set LED color
 * 
 * @param rgb 24-bit RGB color value (0xRRGGBB)
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t led_set_color(uint32_t rgb);

/**
 * @brief Set LED color with individual RGB components
 * 
 * @param r Red component (0-255)
 * @param g Green component (0-255)
 * @param b Blue component (0-255)
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t led_set_rgb(uint8_t r, uint8_t g, uint8_t b);

/**
 * @brief Set LED brightness
 * 
 * @param brightness Brightness level (0-255)
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t led_set_brightness(uint8_t brightness);

/**
 * @brief Turn off LED
 * 
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t led_off(void);

/**
 * @brief Blink LED with specified color and pattern
 * 
 * @param rgb 24-bit RGB color value
 * @param on_ms On duration in milliseconds
 * @param off_ms Off duration in milliseconds
 * @param count Number of blinks (0 = infinite)
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t led_blink(uint32_t rgb, uint32_t on_ms, uint32_t off_ms, uint32_t count);

/**
 * @brief Stop blinking and restore previous color
 * 
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t led_stop_blink(void);

/**
 * @brief Pulse LED (fade in/out effect)
 * 
 * @param rgb 24-bit RGB color value
 * @param period_ms Period of one pulse cycle in milliseconds
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t led_pulse(uint32_t rgb, uint32_t period_ms);

/**
 * @brief Stop pulsing and restore previous color
 * 
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t led_stop_pulse(void);

#ifdef __cplusplus
}
#endif

#endif // LED_CONTROLLER_H
