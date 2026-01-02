/**
 * @file led_controller.c
 * @brief WS2812 RGB LED controller for status indication
 */

#include "led_controller.h"
#include "board_config.h"
#include "led_strip.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"

static const char *TAG = "led";

// LED state
static struct {
    led_strip_handle_t strip;
    bool initialized;
    uint32_t current_color;
    uint8_t current_brightness;
    bool is_blinking;
    bool is_pulsing;
    TaskHandle_t effect_task;
} led_state = {0};

// Forward declarations
static void led_blink_task(void *arg);
static void led_pulse_task(void *arg);

/**
 * @brief Initialize LED controller
 */
esp_err_t led_controller_init(gpio_num_t gpio_pin) {
    if (led_state.initialized) {
        ESP_LOGW(TAG, "LED controller already initialized");
        return ESP_OK;
    }

    ESP_LOGI(TAG, "Initializing LED on GPIO %d", gpio_pin);

    // Configure LED strip
    led_strip_config_t strip_config = {
        .strip_gpio_num = gpio_pin,
        .max_leds = 1,
        .led_pixel_format = LED_PIXEL_FORMAT_GRB,
        .led_model = LED_MODEL_WS2812,
        .flags.invert_out = false,
    };

    led_strip_rmt_config_t rmt_config = {
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .resolution_hz = 10 * 1000 * 1000,  // 10 MHz
        .flags.with_dma = false,
    };

    esp_err_t ret = led_strip_new_rmt_device(&strip_config, &rmt_config, &led_state.strip);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to create LED strip: %s", esp_err_to_name(ret));
        return ret;
    }

    // Initialize state
    led_state.initialized = true;
    led_state.current_color = LED_COLOR_OFF;
    led_state.current_brightness = 255;
    led_state.is_blinking = false;
    led_state.is_pulsing = false;
    led_state.effect_task = NULL;

    // Turn off LED initially
    led_off();

    ESP_LOGI(TAG, "LED controller initialized successfully");
    return ESP_OK;
}

/**
 * @brief Deinitialize LED controller
 */
esp_err_t led_controller_deinit(void) {
    if (!led_state.initialized) {
        return ESP_OK;
    }

    ESP_LOGI(TAG, "Deinitializing LED controller");

    // Stop any effects
    led_stop_blink();
    led_stop_pulse();

    // Turn off LED
    led_off();

    // Delete LED strip
    if (led_state.strip) {
        led_strip_del(led_state.strip);
        led_state.strip = NULL;
    }

    led_state.initialized = false;
    return ESP_OK;
}

/**
 * @brief Set LED color
 */
esp_err_t led_set_color(uint32_t rgb) {
    if (!led_state.initialized) {
        ESP_LOGE(TAG, "LED controller not initialized");
        return ESP_ERR_INVALID_STATE;
    }

    uint8_t r = (rgb >> 16) & 0xFF;
    uint8_t g = (rgb >> 8) & 0xFF;
    uint8_t b = rgb & 0xFF;

    return led_set_rgb(r, g, b);
}

/**
 * @brief Set LED color with individual RGB components
 */
esp_err_t led_set_rgb(uint8_t r, uint8_t g, uint8_t b) {
    if (!led_state.initialized) {
        ESP_LOGE(TAG, "LED controller not initialized");
        return ESP_ERR_INVALID_STATE;
    }

    // Apply brightness scaling
    r = (r * led_state.current_brightness) / 255;
    g = (g * led_state.current_brightness) / 255;
    b = (b * led_state.current_brightness) / 255;

    esp_err_t ret = led_strip_set_pixel(led_state.strip, 0, r, g, b);
    if (ret != ESP_OK) {
        return ret;
    }

    ret = led_strip_refresh(led_state.strip);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Failed to refresh LED strip: %s", esp_err_to_name(ret));
        return ret;
    }
    
    led_state.current_color = ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
    return ESP_OK;
}

/**
 * @brief Set LED brightness
 */
esp_err_t led_set_brightness(uint8_t brightness) {
    if (!led_state.initialized) {
        ESP_LOGE(TAG, "LED controller not initialized");
        return ESP_ERR_INVALID_STATE;
    }

    led_state.current_brightness = brightness;
    
    // Reapply current color with new brightness
    return led_set_color(led_state.current_color);
}

/**
 * @brief Turn off LED
 */
esp_err_t led_off(void) {
    if (!led_state.initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    esp_err_t ret = led_strip_clear(led_state.strip);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Failed to clear LED strip: %s", esp_err_to_name(ret));
        return ret;
    }
    
    led_state.current_color = LED_COLOR_OFF;
    return ESP_OK;
}

/**
 * @brief Blink LED task
 */
static void led_blink_task(void *arg) {
    typedef struct {
        uint32_t rgb;
        uint32_t on_ms;
        uint32_t off_ms;
        uint32_t count;
    } blink_params_t;

    blink_params_t *params = (blink_params_t *)arg;
    uint32_t blinks = 0;

    ESP_LOGI(TAG, "Blink task started: color=0x%06lX, on=%lu ms, off=%lu ms, count=%lu",
             params->rgb, params->on_ms, params->off_ms, params->count);

    while (led_state.is_blinking) {
        // Turn on
        esp_err_t ret = led_set_color(params->rgb);
        if (ret != ESP_OK) {
            ESP_LOGW(TAG, "Failed to set LED color in blink task");
        }
        vTaskDelay(pdMS_TO_TICKS(params->on_ms));

        if (!led_state.is_blinking) break;

        // Turn off
        ret = led_off();
        if (ret != ESP_OK) {
            ESP_LOGW(TAG, "Failed to turn off LED in blink task");
        }
        vTaskDelay(pdMS_TO_TICKS(params->off_ms));

        blinks++;
        if (params->count > 0 && blinks >= params->count) {
            break;
        }
    }

    led_state.is_blinking = false;
    led_state.effect_task = NULL;
    free(params);
    vTaskDelete(NULL);
}

/**
 * @brief Blink LED with specified color and pattern
 */
esp_err_t led_blink(uint32_t rgb, uint32_t on_ms, uint32_t off_ms, uint32_t count) {
    if (!led_state.initialized) {
        ESP_LOGE(TAG, "LED controller not initialized");
        return ESP_ERR_INVALID_STATE;
    }

    // Stop any existing effect and wait for cleanup
    led_stop_blink();
    led_stop_pulse();
    
    // Ensure LED is off and RMT channel is idle
    led_off();
    
    // Longer delay to ensure RMT channel is fully released
    vTaskDelay(pdMS_TO_TICKS(100));

    // Allocate parameters
    typedef struct {
        uint32_t rgb;
        uint32_t on_ms;
        uint32_t off_ms;
        uint32_t count;
    } blink_params_t;

    blink_params_t *params = malloc(sizeof(blink_params_t));
    if (!params) {
        ESP_LOGE(TAG, "Failed to allocate blink parameters");
        return ESP_ERR_NO_MEM;
    }

    params->rgb = rgb;
    params->on_ms = on_ms;
    params->off_ms = off_ms;
    params->count = count;

    led_state.is_blinking = true;

    BaseType_t ret = xTaskCreate(
        led_blink_task,
        "led_blink",
        4096,  // Increased stack size to prevent overflow
        params,
        5,
        &led_state.effect_task
    );

    if (ret != pdPASS) {
        ESP_LOGE(TAG, "Failed to create blink task");
        led_state.is_blinking = false;
        free(params);
        return ESP_FAIL;
    }

    return ESP_OK;
}

/**
 * @brief Stop blinking
 */
esp_err_t led_stop_blink(void) {
    if (led_state.is_blinking) {
        led_state.is_blinking = false;
        
        // Wait for task to finish properly
        TaskHandle_t task_to_wait = led_state.effect_task;
        if (task_to_wait) {
            // Give task time to clean up
            for (int i = 0; i < 20 && eTaskGetState(task_to_wait) != eDeleted; i++) {
                vTaskDelay(pdMS_TO_TICKS(10));
            }
            led_state.effect_task = NULL;
        }
    }
    return ESP_OK;
}

/**
 * @brief Pulse LED task
 */
static void led_pulse_task(void *arg) {
    typedef struct {
        uint32_t rgb;
        uint32_t period_ms;
    } pulse_params_t;

    pulse_params_t *params = (pulse_params_t *)arg;
    
    uint8_t r = (params->rgb >> 16) & 0xFF;
    uint8_t g = (params->rgb >> 8) & 0xFF;
    uint8_t b = params->rgb & 0xFF;

    ESP_LOGI(TAG, "Pulse task started: color=0x%06lX, period=%lu ms", params->rgb, params->period_ms);

    const uint32_t steps = 50;
    const uint32_t step_delay = params->period_ms / (steps * 2);

    while (led_state.is_pulsing) {
        // Fade in
        for (uint32_t i = 0; i <= steps && led_state.is_pulsing; i++) {
            uint8_t brightness = (i * 255) / steps;
            uint8_t scaled_r = (r * brightness) / 255;
            uint8_t scaled_g = (g * brightness) / 255;
            uint8_t scaled_b = (b * brightness) / 255;
            esp_err_t ret = led_set_rgb(scaled_r, scaled_g, scaled_b);
            if (ret != ESP_OK) {
                ESP_LOGW(TAG, "Failed to set LED in pulse task (fade in)");
            }
            vTaskDelay(pdMS_TO_TICKS(step_delay));
        }

        // Fade out
        for (uint32_t i = steps; i > 0 && led_state.is_pulsing; i--) {
            uint8_t brightness = (i * 255) / steps;
            uint8_t scaled_r = (r * brightness) / 255;
            uint8_t scaled_g = (g * brightness) / 255;
            uint8_t scaled_b = (b * brightness) / 255;
            esp_err_t ret = led_set_rgb(scaled_r, scaled_g, scaled_b);
            if (ret != ESP_OK) {
                ESP_LOGW(TAG, "Failed to set LED in pulse task (fade out)");
            }
            vTaskDelay(pdMS_TO_TICKS(step_delay));
        }
    }

    led_state.is_pulsing = false;
    led_state.effect_task = NULL;
    free(params);
    vTaskDelete(NULL);
}

/**
 * @brief Pulse LED (fade in/out effect)
 */
esp_err_t led_pulse(uint32_t rgb, uint32_t period_ms) {
    if (!led_state.initialized) {
        ESP_LOGE(TAG, "LED controller not initialized");
        return ESP_ERR_INVALID_STATE;
    }

    // Stop any existing effect and wait for cleanup
    led_stop_blink();
    led_stop_pulse();
    
    // Ensure LED is off and RMT channel is idle
    led_off();
    
    // Delay to ensure RMT channel is fully released
    vTaskDelay(pdMS_TO_TICKS(100));

    // Allocate parameters
    typedef struct {
        uint32_t rgb;
        uint32_t period_ms;
    } pulse_params_t;

    pulse_params_t *params = malloc(sizeof(pulse_params_t));
    if (!params) {
        ESP_LOGE(TAG, "Failed to allocate pulse parameters");
        return ESP_ERR_NO_MEM;
    }

    params->rgb = rgb;
    params->period_ms = period_ms;

    led_state.is_pulsing = true;

    BaseType_t ret = xTaskCreate(
        led_pulse_task,
        "led_pulse",
        4096,  // Increased stack size to prevent overflow
        params,
        5,
        &led_state.effect_task
    );

    if (ret != pdPASS) {
        ESP_LOGE(TAG, "Failed to create pulse task");
        led_state.is_pulsing = false;
        free(params);
        return ESP_FAIL;
    }

    return ESP_OK;
}

/**
 * @brief Stop pulsing
 */
esp_err_t led_stop_pulse(void) {
    if (led_state.is_pulsing) {
        led_state.is_pulsing = false;
        
        // Wait for task to finish properly
        TaskHandle_t task_to_wait = led_state.effect_task;
        if (task_to_wait) {
            // Give task time to clean up
            for (int i = 0; i < 20 && eTaskGetState(task_to_wait) != eDeleted; i++) {
                vTaskDelay(pdMS_TO_TICKS(10));
            }
            led_state.effect_task = NULL;
        }
    }
    return ESP_OK;
}
