/**
 * @file jack_detector.c
 * @brief 3.5mm Audio Jack Detection Implementation
 */

#include "jack_detector.h"
#include "aic3204_driver.h"
#include "board_config.h"
#include "esp_log.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/timers.h"

static const char *TAG = "jack_detector";

// Module state
static bool is_initialized = false;
static bool jack_is_plugged = false;
static audio_output_t current_output = AUDIO_OUTPUT_SPEAKER;
static jack_detect_callback_t event_callback = NULL;
static void *callback_user_data = NULL;

// Debounce timer
static TimerHandle_t debounce_timer = NULL;
static volatile bool debounce_pending = false;

/**
 * @brief Apply audio output configuration to AIC3204
 */
static esp_err_t apply_output_config(audio_output_t output) {
    esp_err_t ret;

    if (output == AUDIO_OUTPUT_HEADPHONE) {
        // Enable headphone output, disable speaker
        ESP_LOGI(TAG, "Switching to headphone output (3.5mm jack)");
        ret = aic3204_enable_headphone_output(true);
        if (ret != ESP_OK) return ret;

        ret = aic3204_enable_speaker_output(false);
        if (ret != ESP_OK) return ret;

    } else {
        // Enable speaker output, disable headphone
        ESP_LOGI(TAG, "Switching to speaker output (JST connector)");
        ret = aic3204_enable_speaker_output(true);
        if (ret != ESP_OK) return ret;

        ret = aic3204_enable_headphone_output(false);
        if (ret != ESP_OK) return ret;
    }

    current_output = output;
    return ESP_OK;
}

/**
 * @brief Debounce timer callback
 *
 * Called after debounce period to confirm jack state change
 */
static void debounce_timer_callback(TimerHandle_t xTimer) {
    if (!debounce_pending) {
        return;
    }

    debounce_pending = false;

    // Read current GPIO state
    int level = gpio_get_level(AUDIO_JACK_DETECT_PIN);

    // With pull-up resistor:
    // LOW (0) = Jack not plugged (MICDET connected to GND)
    // HIGH (1) = Jack plugged in (MICDET floating, pulled high)
    bool new_jack_state = (level == 1);

    // Check if state actually changed
    if (new_jack_state == jack_is_plugged) {
        ESP_LOGD(TAG, "Debounce: No state change, false alarm");
        return;
    }

    // Update state
    jack_is_plugged = new_jack_state;
    audio_output_t new_output = jack_is_plugged ? AUDIO_OUTPUT_HEADPHONE : AUDIO_OUTPUT_SPEAKER;

    ESP_LOGI(TAG, "Jack %s detected", jack_is_plugged ? "PLUGGED IN" : "UNPLUGGED");

    // Apply new output configuration
    esp_err_t ret = apply_output_config(new_output);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to apply output configuration");
    }

    // Call user callback
    if (event_callback != NULL) {
        event_callback(new_output, callback_user_data);
    }
}

/**
 * @brief GPIO interrupt handler for jack detection
 *
 * Starts debounce timer on any edge
 */
static void IRAM_ATTR jack_detect_isr_handler(void *arg) {
    // Set debounce pending flag
    debounce_pending = true;

    // Start/reset debounce timer from ISR
    BaseType_t xHigherPriorityTaskWoken = pdFALSE;
    xTimerStartFromISR(debounce_timer, &xHigherPriorityTaskWoken);

    if (xHigherPriorityTaskWoken) {
        portYIELD_FROM_ISR();
    }
}

esp_err_t jack_detector_init(void) {
    if (is_initialized) {
        ESP_LOGW(TAG, "Jack detector already initialized");
        return ESP_OK;
    }

    ESP_LOGI(TAG, "Initializing jack detector on GPIO %d", AUDIO_JACK_DETECT_PIN);

    // Configure GPIO for MICDET pin
    gpio_config_t io_conf = {
        .intr_type = GPIO_INTR_ANYEDGE,     // Trigger on both rising and falling edges
        .mode = GPIO_MODE_INPUT,
        .pin_bit_mask = (1ULL << AUDIO_JACK_DETECT_PIN),
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .pull_up_en = GPIO_PULLUP_ENABLE     // Enable pull-up (MICDET floats when plugged)
    };

    esp_err_t ret = gpio_config(&io_conf);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to configure GPIO: %s", esp_err_to_name(ret));
        return ret;
    }

    // Create debounce timer
    debounce_timer = xTimerCreate("jack_debounce",
                                   pdMS_TO_TICKS(JACK_DEBOUNCE_MS),
                                   pdFALSE,  // One-shot timer
                                   NULL,
                                   debounce_timer_callback);

    if (debounce_timer == NULL) {
        ESP_LOGE(TAG, "Failed to create debounce timer");
        return ESP_ERR_NO_MEM;
    }

    // Read initial jack state
    int initial_level = gpio_get_level(AUDIO_JACK_DETECT_PIN);
    jack_is_plugged = (initial_level == 1);
    current_output = jack_is_plugged ? AUDIO_OUTPUT_HEADPHONE : AUDIO_OUTPUT_SPEAKER;

    ESP_LOGI(TAG, "Initial jack state: %s", jack_is_plugged ? "PLUGGED IN" : "NOT PLUGGED");

    // Apply initial output configuration
    ret = apply_output_config(current_output);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Failed to apply initial output configuration");
    }

    // Install GPIO ISR handler
    ret = gpio_install_isr_service(ESP_INTR_FLAG_LEVEL3);
    if (ret != ESP_OK && ret != ESP_ERR_INVALID_STATE) {
        // ESP_ERR_INVALID_STATE means ISR service is already installed (e.g., by button handler)
        ESP_LOGE(TAG, "Failed to install ISR service: %s", esp_err_to_name(ret));
        xTimerDelete(debounce_timer, 0);
        return ret;
    }

    // Hook ISR handler for MICDET pin
    ret = gpio_isr_handler_add(AUDIO_JACK_DETECT_PIN, jack_detect_isr_handler, NULL);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to add ISR handler: %s", esp_err_to_name(ret));
        xTimerDelete(debounce_timer, 0);
        return ret;
    }

    is_initialized = true;
    ESP_LOGI(TAG, "Jack detector initialized successfully");

    return ESP_OK;
}

esp_err_t jack_detector_deinit(void) {
    if (!is_initialized) {
        ESP_LOGW(TAG, "Jack detector not initialized");
        return ESP_OK;
    }

    // Remove ISR handler
    gpio_isr_handler_remove(AUDIO_JACK_DETECT_PIN);

    // Delete debounce timer
    if (debounce_timer != NULL) {
        xTimerDelete(debounce_timer, portMAX_DELAY);
        debounce_timer = NULL;
    }

    is_initialized = false;
    ESP_LOGI(TAG, "Jack detector deinitialized");

    return ESP_OK;
}

esp_err_t jack_detector_register_callback(jack_detect_callback_t callback, void *user_data) {
    if (!is_initialized) {
        ESP_LOGE(TAG, "Jack detector not initialized");
        return ESP_ERR_INVALID_STATE;
    }

    event_callback = callback;
    callback_user_data = user_data;

    ESP_LOGI(TAG, "Callback registered");
    return ESP_OK;
}

esp_err_t jack_detector_get_state(bool *is_plugged) {
    if (is_plugged == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (!is_initialized) {
        ESP_LOGE(TAG, "Jack detector not initialized");
        return ESP_ERR_INVALID_STATE;
    }

    *is_plugged = jack_is_plugged;
    return ESP_OK;
}

esp_err_t jack_detector_get_output(audio_output_t *output) {
    if (output == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (!is_initialized) {
        ESP_LOGE(TAG, "Jack detector not initialized");
        return ESP_ERR_INVALID_STATE;
    }

    *output = current_output;
    return ESP_OK;
}

esp_err_t jack_detector_set_output(audio_output_t output) {
    if (!is_initialized) {
        ESP_LOGE(TAG, "Jack detector not initialized");
        return ESP_ERR_INVALID_STATE;
    }

    ESP_LOGI(TAG, "Manually setting output to %s",
             output == AUDIO_OUTPUT_HEADPHONE ? "HEADPHONE" : "SPEAKER");

    return apply_output_config(output);
}
