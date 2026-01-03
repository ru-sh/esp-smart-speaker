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
#include "esp_heap_caps.h"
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

// Recording buffer
static uint8_t *recording_buffer = NULL;

// Check if PSRAM is available at compile time
#ifdef CONFIG_SPIRAM
    #define REC_DURATION_MS 15000  // 15 seconds max with VAD (requires PSRAM)
    #define REC_BUFFER_SIZE (48000 * 2 * 4 * REC_DURATION_MS / 1000) // 15 sec at 48kHz, stereo, 32-bit = 5760KB (~5.6MB)
#else
    #define REC_DURATION_MS 5000   // 5 seconds max without PSRAM
    #define REC_BUFFER_SIZE (48000 * 2 * 4 * REC_DURATION_MS / 1000) // 5 sec at 48kHz, stereo, 32-bit = 1920KB
#endif

static void check_i2s_data_pin_activity(int pin, int duration_ms) {
    ESP_LOGI(TAG, "Checking activity on GPIO %d for %d ms...", pin, duration_ms);
    int transitions = 0;
    int last_level = gpio_get_level((gpio_num_t)pin);
    uint32_t start = xTaskGetTickCount();
    while ((xTaskGetTickCount() - start) < pdMS_TO_TICKS(duration_ms)) {
        int level = gpio_get_level((gpio_num_t)pin);
        if (level != last_level) {
            transitions++;
            last_level = level;
        }
    }
    ESP_LOGI(TAG, "GPIO %d transitions: %d", pin, transitions);
}

// Button callback handler
static void button_event_handler(button_event_t event) {
    switch (event) {
        case BUTTON_EVENT_SHORT_PRESS:
            ESP_LOGI(TAG, "Button: SHORT PRESS - Starting Interaction");
            
            // Check if busy
            if (audio_playback_get_state() != AUDIO_PLAYBACK_STATE_IDLE) {
                ESP_LOGW(TAG, "System busy, stopping...");
                audio_playback_stop();
                led_set_color(LED_STATUS_IDLE);
                return;
            }

            // 1. Play Notification
            led_set_color(LED_STATUS_PLAYING);
            ESP_LOGI(TAG, "Playing notification...");
            esp_err_t ret = audio_playback_play_file(CONFIG_WAV_FILE_PATH);
            if (ret != ESP_OK) {
                ESP_LOGE(TAG, "Failed to play notification");
                led_blink(LED_STATUS_ERROR, 200, 200, 3);
                led_set_color(LED_STATUS_IDLE);
                return;
            }

            // 2. Record Audio
            if (recording_buffer == NULL) {
                // Print heap info before allocation
                ESP_LOGI(TAG, "=== Memory Status Before Allocation ===");
                ESP_LOGI(TAG, "Free PSRAM: %lu bytes", heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
                ESP_LOGI(TAG, "Free internal: %lu bytes", heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
                ESP_LOGI(TAG, "Largest free PSRAM block: %lu bytes", heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM));
                ESP_LOGI(TAG, "Trying to allocate: %d bytes (%d KB) for %d ms recording",
                         REC_BUFFER_SIZE, REC_BUFFER_SIZE / 1024, REC_DURATION_MS);

                // Try to allocate in PSRAM first, then internal RAM
                recording_buffer = heap_caps_malloc(REC_BUFFER_SIZE, MALLOC_CAP_SPIRAM);
                if (recording_buffer == NULL) {
                    ESP_LOGW(TAG, "Failed to allocate in PSRAM, trying internal RAM...");
                    recording_buffer = malloc(REC_BUFFER_SIZE);
                }
            }

            if (recording_buffer == NULL) {
                ESP_LOGE(TAG, "Failed to allocate recording buffer (%d bytes = %d KB)",
                         REC_BUFFER_SIZE, REC_BUFFER_SIZE / 1024);
                ESP_LOGE(TAG, "=== Memory Status After Failed Allocation ===");
                ESP_LOGE(TAG, "Free PSRAM: %lu bytes", heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
                ESP_LOGE(TAG, "Free internal: %lu bytes", heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
                led_blink(LED_STATUS_ERROR, 200, 200, 3);
                led_set_color(LED_STATUS_IDLE);
                return;
            }

            ESP_LOGI(TAG, "Recording buffer allocated successfully at %p", recording_buffer);

            led_set_color(LED_STATUS_RECORDING);
            ESP_LOGI(TAG, "Recording %d ms (target: %d bytes)...", REC_DURATION_MS, REC_BUFFER_SIZE);
            
            // Debug: Dump XU316 registers
            xu316_dump_config();
            
            // Ensure XU316 is in correct state (unmuted)
            // xu316_enable_playback(true); // Removed as suspected cause of recording failure
            xu316_set_mute(false);
            
            // Check signal activity on I2S data pin
            gpio_config_t io_conf = {};
            io_conf.intr_type = GPIO_INTR_DISABLE;
            io_conf.mode = GPIO_MODE_INPUT;
            io_conf.pin_bit_mask = (1ULL << I2S_DATA_IN_PIN);
            io_conf.pull_down_en = 0;
            io_conf.pull_up_en = 0;
            gpio_config(&io_conf);
            check_i2s_data_pin_activity(I2S_DATA_IN_PIN, 50);
            
            size_t bytes_recorded = 0;
            ret = audio_record_sync(recording_buffer, REC_BUFFER_SIZE, REC_DURATION_MS, &bytes_recorded);
            if (ret != ESP_OK || bytes_recorded == 0) {
                ESP_LOGE(TAG, "Recording failed (recorded %d bytes)", bytes_recorded);
                led_blink(LED_STATUS_ERROR, 200, 200, 3);
                led_set_color(LED_STATUS_IDLE);
                return;
            }
            ESP_LOGI(TAG, "Recording finished: %d bytes captured", bytes_recorded);

            // 3. Playback Recorded Audio
            led_set_color(LED_STATUS_PLAYING);
            ESP_LOGI(TAG, "Playing back recorded audio (%d bytes)...", bytes_recorded);
            ret = audio_playback_buffer_sync(recording_buffer, bytes_recorded);
            if (ret != ESP_OK) {
                ESP_LOGE(TAG, "Playback failed after playing some of the %d bytes", bytes_recorded);
                led_blink(LED_STATUS_ERROR, 200, 200, 3);
            } else {
                ESP_LOGI(TAG, "Playback finished: %d bytes played", bytes_recorded);
            }

            led_set_color(LED_STATUS_IDLE);
            ESP_LOGI(TAG, "Interaction complete");
            
            // Ensure I2S is stopped and cleaned up
            audio_playback_stop();
            break;

        case BUTTON_EVENT_LONG_PRESS:
            ESP_LOGI(TAG, "Button: LONG PRESS - Volume control demo");
            // Cycle through volume levels
            static uint8_t volume_level = 0;
            uint8_t volumes[] = {0x00, 0x10, 0x20, 0x30}; 
            const char *volume_names[] = {"LOW", "MEDIUM", "HIGH", "MAX"};
            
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

    // Debug: Check PSRAM availability
    ESP_LOGI(TAG, "=== Memory Configuration ===");
    ESP_LOGI(TAG, "Total heap: %lu bytes", esp_get_free_heap_size());
    ESP_LOGI(TAG, "PSRAM heap: %lu bytes", heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
    ESP_LOGI(TAG, "Internal heap: %lu bytes", heap_caps_get_free_size(MALLOC_CAP_INTERNAL));

#ifdef CONFIG_SPIRAM
    ESP_LOGI(TAG, "SPIRAM config: ENABLED");
    ESP_LOGI(TAG, "SPIRAM mode: %s", "OCTAL");
    ESP_LOGI(TAG, "SPIRAM type: %s", "ESP-PSRAM64");
#else
    ESP_LOGW(TAG, "SPIRAM config: DISABLED - PSRAM will not work!");
#endif
    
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

        // Enable Power Amplifier (PA)
        ESP_LOGI(TAG, "Enabling Power Amplifier...");
        ret = xu316_enable_pa(true);
        if (ret != ESP_OK) {
            ESP_LOGW(TAG, "Failed to enable PA: %s", esp_err_to_name(ret));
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
    // Configure Audio Output (Speaker by default)
    // ========================================================================
    // Note: MICDET pin is not connected to ESP32 on this board.
    // Audio output is manually configured to both speaker (JST) and headphones (3.5mm)
    // for this demonstration, or can be toggled via software.
    ESP_LOGI(TAG, "Configuring audio output path...");

    ret = aic3204_enable_speaker_output(true);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Failed to enable speaker output: %s", esp_err_to_name(ret));
    }

    ret = aic3204_enable_headphone_output(true);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Failed to enable headphone output: %s", esp_err_to_name(ret));
    }

    ESP_LOGI(TAG, "Audio output configured: Speaker enabled, Headphone enabled");

    ESP_LOGI(TAG, "");
    ESP_LOGI(TAG, "Test Instructions:");
    ESP_LOGI(TAG, "- Short press button: Play/Stop WAV file + Record with VAD");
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
