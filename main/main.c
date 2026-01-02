/**
 * @file tcp_client_main.c
 * @brief ESP32-S3 Smart Speaker Main Application
 *
 * Phase 2: Audio Playback
 * - SPIFFS filesystem
 * - I2C communication (AIC3204 + XU316)
 * - Button handler
 * - LED controller
 * - WAV file playback
 * - I2S audio output
 */

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "esp_netif.h"
#include "esp_event.h"
#include "protocol_examples_common.h"

#include "board_config.h"
#include "app_config.h"
#include "filesystem_manager.h"
#include "i2c_manager.h"
#include "aic3204_driver.h"
#include "xu316_driver.h"
#include "button_handler.h"
#include "led_controller.h"
#include "audio_playback.h"

static const char *TAG = "smart_speaker";

// Playback completion callback
static void playback_complete_callback(bool success, void *user_data) {
    if (success) {
        ESP_LOGI(TAG, "Playback completed successfully");
        led_set_color(LED_STATUS_IDLE);
    } else {
        ESP_LOGE(TAG, "Playback failed");
        led_blink(LED_STATUS_ERROR, 200, 200, 3);
        vTaskDelay(pdMS_TO_TICKS(1000));
        led_set_color(LED_STATUS_IDLE);
    }
}

// Button callback handler
static void button_event_handler(button_event_t event) {
    switch (event) {
        case BUTTON_EVENT_SHORT_PRESS:
            ESP_LOGI(TAG, "Button: SHORT PRESS - Playing audio");
            
            // Check if already playing
            if (audio_playback_is_playing()) {
                ESP_LOGW(TAG, "Already playing, stopping...");
                audio_playback_stop();
                led_set_color(LED_STATUS_IDLE);
            } else {
                // Set LED to playing status
                led_set_color(LED_STATUS_PLAYING);
                
                // Play WAV file asynchronously
                esp_err_t ret = audio_playback_play_file_async(
                    CONFIG_WAV_FILE_PATH,
                    playback_complete_callback,
                    NULL
                );
                
                if (ret != ESP_OK) {
                    ESP_LOGE(TAG, "Failed to start playback: %s", esp_err_to_name(ret));
                    led_blink(LED_STATUS_ERROR, 200, 200, 3);
                    vTaskDelay(pdMS_TO_TICKS(1000));
                    led_set_color(LED_STATUS_IDLE);
                }
            }
            break;

        case BUTTON_EVENT_LONG_PRESS:
            ESP_LOGI(TAG, "Button: LONG PRESS - Volume control demo");
            // Cycle through volume levels
            static uint8_t volume_level = 0;
            uint8_t volumes[] = {0x00, 0x10, 0x20, 0x30};  // Loud to quiet
            const char *volume_names[] = {"MAX", "HIGH", "MEDIUM", "LOW"};
            
            audio_playback_set_volume(volumes[volume_level]);
            ESP_LOGI(TAG, "Volume set to: %s (0x%02X)",
                     volume_names[volume_level], volumes[volume_level]);
            
            // Visual feedback
            led_blink(LED_COLOR_YELLOW, 100, 100, volume_level + 1);
            vTaskDelay(pdMS_TO_TICKS(500));
            led_set_color(LED_STATUS_IDLE);
            
            volume_level = (volume_level + 1) % 4;
            break;

        case BUTTON_EVENT_RELEASED:
            ESP_LOGI(TAG, "Button: RELEASED");
            // No action on release for Phase 2
            break;

        default:
            break;
    }
}

void app_main(void) {
    ESP_LOGI(TAG, "=== XIAO ReSpeaker Lite Smart Speaker ===");
    ESP_LOGI(TAG, "Version: %s", APP_VERSION_STRING);
    ESP_LOGI(TAG, "Phase 2: Audio Playback");
    
    // ========================================================================
    // Initialize NVS
    // ========================================================================
    ESP_LOGI(TAG, "Initializing NVS...");
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);
    
    // ========================================================================
    // Initialize Network Stack (for future use)
    // ========================================================================
    ESP_LOGI(TAG, "Initializing network stack...");
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    
    // ========================================================================
    // Initialize SPIFFS Filesystem
    // ========================================================================
    ESP_LOGI(TAG, "Initializing SPIFFS...");
    ret = filesystem_init();
    if (ret == ESP_OK) {
        size_t total, used;
        filesystem_get_usage(&total, &used);
        ESP_LOGI(TAG, "SPIFFS: %d KB total, %d KB used", total / 1024, used / 1024);
        filesystem_list_files();
    } else {
        ESP_LOGW(TAG, "SPIFFS initialization failed: %s", esp_err_to_name(ret));
    }
    
    // ========================================================================
    // Initialize I2C Bus
    // ========================================================================
    ESP_LOGI(TAG, "Initializing I2C bus...");
    ret = i2c_manager_init();
    if (ret == ESP_OK) {
        ESP_LOGI(TAG, "I2C bus initialized successfully");
        
        // Scan I2C bus for devices
        ESP_LOGI(TAG, "Scanning I2C bus...");
        i2c_scan_bus();
    } else {
        ESP_LOGE(TAG, "I2C initialization failed: %s", esp_err_to_name(ret));
    }
    
    // ========================================================================
    // Initialize AIC3204 Codec
    // ========================================================================
    // NOTE: The AIC3204 codec is initialized by the XU316 firmware.
    // We strictly avoid calling aic3204_init() here because it performs a 
    // reset that wipes the XU316's configuration and breaks audio playback.
    
    // Set default volume (safe to call as it doesn't reset the codec)
    ESP_LOGI(TAG, "Setting AIC3204 volume...");
    ret = aic3204_set_volume(CONFIG_AIC3204_DEFAULT_VOLUME);
    if (ret == ESP_OK) {
        ESP_LOGI(TAG, "Volume set to 0x%02X", CONFIG_AIC3204_DEFAULT_VOLUME);
    } else {
        ESP_LOGW(TAG, "Failed to set volume: %s", esp_err_to_name(ret));
    }
    
    // ========================================================================
    // Initialize XU316 Audio Processor
    // ========================================================================
    ESP_LOGI(TAG, "Initializing XU316 processor...");
    ret = xu316_init();
    if (ret == ESP_OK) {
        ESP_LOGI(TAG, "XU316 initialized successfully");
        
        // Unmute XU316
        xu316_set_mute(false);
        
        // Read VNR value
        uint8_t vnr_value;
        if (xu316_get_vnr(&vnr_value) == ESP_OK) {
            ESP_LOGI(TAG, "XU316 VNR value: %d", vnr_value);
        }
    } else {
        ESP_LOGW(TAG, "XU316 initialization failed: %s", esp_err_to_name(ret));
    }
    
    // ========================================================================
    // Initialize LED Controller
    // ========================================================================
    ESP_LOGI(TAG, "Initializing LED controller...");
    ret = led_controller_init(RGB_LED_PIN);
    if (ret == ESP_OK) {
        ESP_LOGI(TAG, "LED controller initialized successfully");
        
        // Show startup sequence
        led_set_color(LED_COLOR_RED);
        vTaskDelay(pdMS_TO_TICKS(300));
        led_set_color(LED_COLOR_GREEN);
        vTaskDelay(pdMS_TO_TICKS(300));
        led_set_color(LED_COLOR_BLUE);
        vTaskDelay(pdMS_TO_TICKS(300));
        
        // Set to idle status
        led_set_color(LED_STATUS_IDLE);
    } else {
        ESP_LOGE(TAG, "LED initialization failed: %s", esp_err_to_name(ret));
    }
    
    // ========================================================================
    // Initialize Button Handler
    // ========================================================================
    ESP_LOGI(TAG, "Initializing button handler...");
    ret = button_handler_init(USR_BUTTON_PIN);
    if (ret == ESP_OK) {
        ESP_LOGI(TAG, "Button handler initialized successfully");
        
        // Register button callback
        button_register_callback(button_event_handler);
        ESP_LOGI(TAG, "Button callback registered");
    } else {
        ESP_LOGE(TAG, "Button initialization failed: %s", esp_err_to_name(ret));
    }
    
    // ========================================================================
    // Initialize Audio Playback Subsystem
    // ========================================================================
    ESP_LOGI(TAG, "Initializing audio playback...");
    ret = audio_playback_init();
    if (ret == ESP_OK) {
        ESP_LOGI(TAG, "Audio playback initialized successfully");
    } else {
        ESP_LOGE(TAG, "Audio playback initialization failed: %s", esp_err_to_name(ret));
    }
    
    // ========================================================================
    // Phase 2 Complete
    // ========================================================================
    ESP_LOGI(TAG, "========================================");
    ESP_LOGI(TAG, "Phase 2 Audio Playback Ready!");
    ESP_LOGI(TAG, "========================================");
    ESP_LOGI(TAG, "");
    ESP_LOGI(TAG, "Test Instructions:");
    ESP_LOGI(TAG, "- Short press button: Play/Stop WAV file");
    ESP_LOGI(TAG, "- Long press button: Cycle volume levels");
    ESP_LOGI(TAG, "");
    ESP_LOGI(TAG, "WAV file path: %s", CONFIG_WAV_FILE_PATH);
    ESP_LOGI(TAG, "");
    ESP_LOGI(TAG, "System ready and waiting for user input...");
    
    // Blink LED to indicate ready state
    led_blink(LED_COLOR_GREEN, 200, 200, 3);
    
    // ========================================================================
    // Auto-play on Startup
    // ========================================================================
    ESP_LOGI(TAG, "Auto-playing notification on startup...");
    vTaskDelay(pdMS_TO_TICKS(1000));  // Wait for LED blink to complete
    
    // Simulate button press to play audio
    button_event_handler(BUTTON_EVENT_SHORT_PRESS);
    
    // ========================================================================
    // Main Loop
    // ========================================================================
    while (1) {
        // Main loop - all work is done in tasks and callbacks
        vTaskDelay(pdMS_TO_TICKS(1000));
        
        // Periodic status update with playback statistics
        static uint32_t loop_count = 0;
        if (++loop_count % 60 == 0) {  // Every 60 seconds
            ESP_LOGI(TAG, "System running... (uptime: %lu seconds)", loop_count);
            
            // Print playback statistics
            audio_playback_stats_t stats;
            if (audio_playback_get_stats(&stats) == ESP_OK) {
                ESP_LOGI(TAG, "Playback stats: %lu files, %lu bytes, %lu ms",
                         stats.files_played, stats.total_bytes_played, stats.playback_time_ms);
            }
        }
    }
}
