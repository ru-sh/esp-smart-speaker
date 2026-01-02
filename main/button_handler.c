/**
 * @file button_handler.c
 * @brief User button handler with debouncing and long press detection
 */

#include "button_handler.h"
#include "board_config.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/timers.h"
#include "esp_log.h"
#include <string.h>

static const char *TAG = "button";

// Button state tracking
static struct {
    gpio_num_t gpio_num;
    bool initialized;
    bool is_pressed;
    bool long_press_triggered;
    uint32_t press_start_time;
    button_callback_t callback;
    TimerHandle_t debounce_timer;
    TaskHandle_t button_task;
} button_state = {0};

// Forward declarations
static void button_task(void *arg);
static void IRAM_ATTR button_isr_handler(void *arg);

/**
 * @brief Initialize button handler
 */
esp_err_t button_handler_init(gpio_num_t gpio_num) {
    if (button_state.initialized) {
        ESP_LOGW(TAG, "Button handler already initialized");
        return ESP_OK;
    }

    ESP_LOGI(TAG, "Initializing button on GPIO %d", gpio_num);

    // Configure GPIO
    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << gpio_num),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,  // Active-low button with pull-up
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_ANYEDGE,
    };
    
    esp_err_t ret = gpio_config(&io_conf);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to configure GPIO: %s", esp_err_to_name(ret));
        return ret;
    }

    // Initialize state
    button_state.gpio_num = gpio_num;
    button_state.is_pressed = false;
    button_state.long_press_triggered = false;
    button_state.press_start_time = 0;
    button_state.callback = NULL;

    // Create button monitoring task
    BaseType_t task_ret = xTaskCreate(
        button_task,
        "button_task",
        4096,  // Increased stack size to prevent overflow
        NULL,
        5,
        &button_state.button_task
    );

    if (task_ret != pdPASS) {
        ESP_LOGE(TAG, "Failed to create button task");
        return ESP_FAIL;
    }

    // Install ISR service and add handler
    ret = gpio_install_isr_service(0);
    if (ret != ESP_OK && ret != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "Failed to install ISR service: %s", esp_err_to_name(ret));
        vTaskDelete(button_state.button_task);
        return ret;
    }

    ret = gpio_isr_handler_add(gpio_num, button_isr_handler, NULL);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to add ISR handler: %s", esp_err_to_name(ret));
        vTaskDelete(button_state.button_task);
        return ret;
    }

    button_state.initialized = true;
    ESP_LOGI(TAG, "Button handler initialized successfully");

    return ESP_OK;
}

/**
 * @brief Deinitialize button handler
 */
esp_err_t button_handler_deinit(void) {
    if (!button_state.initialized) {
        return ESP_OK;
    }

    ESP_LOGI(TAG, "Deinitializing button handler");

    // Remove ISR handler
    gpio_isr_handler_remove(button_state.gpio_num);

    // Delete task
    if (button_state.button_task) {
        vTaskDelete(button_state.button_task);
        button_state.button_task = NULL;
    }

    // Reset GPIO
    gpio_reset_pin(button_state.gpio_num);

    button_state.initialized = false;
    return ESP_OK;
}

/**
 * @brief Register callback for button events
 */
esp_err_t button_register_callback(button_callback_t callback) {
    if (!button_state.initialized) {
        ESP_LOGE(TAG, "Button handler not initialized");
        return ESP_ERR_INVALID_STATE;
    }

    button_state.callback = callback;
    ESP_LOGI(TAG, "Button callback registered");
    return ESP_OK;
}

/**
 * @brief Get current button state
 */
bool button_is_pressed(void) {
    if (!button_state.initialized) {
        return false;
    }
    return button_state.is_pressed;
}

/**
 * @brief Poll for button events
 */
button_event_t button_poll(void) {
    // This function is mainly for compatibility
    // Events are handled by the task and callback
    return BUTTON_EVENT_NONE;
}

/**
 * @brief Button ISR handler
 */
static void IRAM_ATTR button_isr_handler(void *arg) {
    // Just notify the task, don't do heavy processing in ISR
    BaseType_t xHigherPriorityTaskWoken = pdFALSE;
    if (button_state.button_task) {
        vTaskNotifyGiveFromISR(button_state.button_task, &xHigherPriorityTaskWoken);
        portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
    }
    // Note: Cannot use ESP_LOGI in ISR, but notification should wake the task
}

/**
 * @brief Button monitoring task
 */
static void button_task(void *arg) {
    uint32_t last_change_time = 0;
    bool last_stable_state = false;
    bool last_raw_state = false;
    uint32_t poll_count = 0;
    
    ESP_LOGI(TAG, "Button task started");
    
    // Read initial state
    int initial_level = gpio_get_level(button_state.gpio_num);
    last_stable_state = (initial_level == 0);
    last_raw_state = last_stable_state;
    ESP_LOGI(TAG, "Initial button state: %s (GPIO level: %d)",
             last_stable_state ? "PRESSED" : "RELEASED", initial_level);

    while (1) {
        // Wait for notification from ISR or timeout
        uint32_t notification = ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(100));
        
        // Periodic debug logging
        if (++poll_count % 50 == 0) {  // Every 5 seconds
            int current_level = gpio_get_level(button_state.gpio_num);
            ESP_LOGI(TAG, "Button poll: GPIO=%d, notifications=%lu", current_level, notification);
        }

        // Read current button state (active low)
        int level = gpio_get_level(button_state.gpio_num);
        bool current_state = (level == 0);  // Pressed when low

        uint32_t current_time = xTaskGetTickCount() * portTICK_PERIOD_MS;

        // Debouncing logic
        if (current_state != last_raw_state) {
            // State changed, record the time
            last_change_time = current_time;
            last_raw_state = current_state;
        } else if (current_state != last_stable_state) {
            // State has been consistent, check if debounce period has passed
            if (current_time - last_change_time >= BUTTON_DEBOUNCE_MS) {
                // State is stable, update stable state
                last_stable_state = current_state;
                
                if (current_state) {
                    // Button pressed
                    button_state.is_pressed = true;
                    button_state.press_start_time = current_time;
                    button_state.long_press_triggered = false;
                    ESP_LOGI(TAG, "Button pressed");
                } else {
                    // Button released
                    button_state.is_pressed = false;
                    uint32_t press_duration = current_time - button_state.press_start_time;
                    
                    button_event_t event = BUTTON_EVENT_RELEASED;
                    
                    if (!button_state.long_press_triggered) {
                        if (press_duration < BUTTON_LONG_PRESS_MS) {
                            event = BUTTON_EVENT_SHORT_PRESS;
                            ESP_LOGI(TAG, "Short press detected (%lu ms)", press_duration);
                        }
                    }
                    
                    // Call callback
                    if (button_state.callback && event != BUTTON_EVENT_RELEASED) {
                        button_state.callback(event);
                    }
                    
                    ESP_LOGI(TAG, "Button released");
                }
            }
        }

        // Check for long press
        if (button_state.is_pressed && !button_state.long_press_triggered) {
            uint32_t press_duration = current_time - button_state.press_start_time;
            if (press_duration >= BUTTON_LONG_PRESS_MS) {
                button_state.long_press_triggered = true;
                ESP_LOGI(TAG, "Long press detected (%lu ms)", press_duration);
                
                // Call callback
                if (button_state.callback) {
                    button_state.callback(BUTTON_EVENT_LONG_PRESS);
                }
            }
        }
    }
}
