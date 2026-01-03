/**
 * @file audio_playback.c
 * @brief Audio playback and recording management implementation
 */

#include "audio_playback.h"
#include "wav_decoder.h"
#include "i2s_driver.h"
#include "filesystem_manager.h"
#include "aic3204_driver.h"
#include "xu316_driver.h"
#include "board_config.h"
#include "app_config.h"
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include <string.h>

static const char *TAG = "audio_playback";

// Playback state
static audio_playback_state_t playback_state = AUDIO_PLAYBACK_STATE_IDLE;
static audio_playback_stats_t playback_stats = {0};
static SemaphoreHandle_t state_mutex = NULL;
static bool is_initialized = false;

// Async playback task
static TaskHandle_t playback_task_handle = NULL;
static audio_playback_callback_t playback_callback = NULL;
static void *playback_callback_user_data = NULL;

// Playback buffer configuration
#define PLAYBACK_CHUNK_SIZE     (4096)  // Bytes to write per I2S transaction
#define PLAYBACK_TASK_STACK     (4096)  // Stack size for async playback task
#define PLAYBACK_TASK_PRIORITY  (5)     // Task priority

/**
 * @brief Async playback task parameters
 */
typedef struct {
    char file_path[256];
    audio_playback_callback_t callback;
    void *user_data;
} playback_task_params_t;

/**
 * @brief Set playback state (thread-safe)
 */
static void set_playback_state(audio_playback_state_t new_state) {
    if (state_mutex != NULL) {
        xSemaphoreTake(state_mutex, portMAX_DELAY);
        playback_state = new_state;
        xSemaphoreGive(state_mutex);
    } else {
        playback_state = new_state;
    }
}

/**
 * @brief Get playback state (thread-safe)
 */
static audio_playback_state_t get_playback_state(void) {
    audio_playback_state_t state;
    if (state_mutex != NULL) {
        xSemaphoreTake(state_mutex, portMAX_DELAY);
        state = playback_state;
        xSemaphoreGive(state_mutex);
    } else {
        state = playback_state;
    }
    return state;
}

/**
 * @brief Core playback function for WAV data in memory
 */
static esp_err_t playback_wav_data(const uint8_t *wav_data, size_t data_size) {
    esp_err_t ret;
    
    // Parse WAV header
    wav_info_t wav_info;
    ret = wav_decoder_parse_header(wav_data, data_size, &wav_info);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to parse WAV header");
        return ret;
    }
    
    // Print WAV information
    wav_decoder_print_info(&wav_info);
    
    // Get audio data pointer
    const uint8_t *audio_data;
    uint32_t audio_size;
    ret = wav_decoder_get_data(wav_data, data_size, &audio_data, &audio_size);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to get audio data");
        return ret;
    }
    
    // Enable XU316 playback mode to generate I2S clocks (BCLK/WS)
    ESP_LOGI(TAG, "Enabling XU316 I2S clock generation for playback...");
    
    // Ensure PA is enabled
    xu316_enable_pa(true);
    
    ret = xu316_enable_playback(true);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Failed to enable XU316 playback mode: %s", esp_err_to_name(ret));
    }
    
    // Small delay to let XU316 start clock generation
    vTaskDelay(pdMS_TO_TICKS(100));
    
    // Configure I2S for this WAV file
    i2s_driver_config_t i2s_cfg = I2S_DRIVER_DEFAULT_CONFIG();
    i2s_cfg.sample_rate = wav_info.sample_rate;
    i2s_cfg.channels = wav_info.num_channels;
    i2s_cfg.direction = I2S_DIR_TX;
    
    // Note: We use 32-bit I2S regardless of WAV bit depth
    i2s_cfg.bits_per_sample = 32;
    
    ret = i2s_driver_init(&i2s_cfg);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize I2S driver");
        xu316_enable_playback(false);
        return ret;
    }
    
    // Start I2S
    ret = i2s_driver_start();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to start I2S driver");
        i2s_driver_deinit();
        xu316_enable_playback(false);
        return ret;
    }
    
    ESP_LOGI(TAG, "Starting playback: %lu bytes, %lu ms duration", 
             audio_size, wav_info.duration_ms);
    
    // Handle different bit depths
    if (wav_info.bits_per_sample == 16) {
        // Convert 16-bit to 32-bit on the fly
        size_t samples_per_chunk = PLAYBACK_CHUNK_SIZE / sizeof(int16_t);
        int32_t *convert_buffer = heap_caps_malloc(samples_per_chunk * sizeof(int32_t), 
                                                     MALLOC_CAP_DMA);
        if (convert_buffer == NULL) {
            ESP_LOGE(TAG, "Failed to allocate conversion buffer");
            i2s_driver_stop();
            i2s_driver_deinit();
            return ESP_ERR_NO_MEM;
        }
        
        size_t offset = 0;
        uint32_t start_time = xTaskGetTickCount() * portTICK_PERIOD_MS;
        
        while (offset < audio_size && get_playback_state() == AUDIO_PLAYBACK_STATE_PLAYING) {
            size_t chunk_size = (audio_size - offset) > PLAYBACK_CHUNK_SIZE ? 
                                PLAYBACK_CHUNK_SIZE : (audio_size - offset);
            size_t num_samples = chunk_size / sizeof(int16_t);
            
            // Convert 16-bit to 32-bit
            wav_decoder_convert_16_to_32((const int16_t *)(audio_data + offset), 
                                          convert_buffer, num_samples);
            
            // Write to I2S
            size_t bytes_written;
            ret = i2s_driver_write(convert_buffer, num_samples * sizeof(int32_t), 
                                   &bytes_written, 1000);
            if (ret != ESP_OK) {
                ESP_LOGE(TAG, "Failed to write to I2S");
                playback_stats.buffer_underruns++;
                break;
            }
            
            offset += chunk_size;
            playback_stats.total_bytes_played += bytes_written;
        }
        
        uint32_t end_time = xTaskGetTickCount() * portTICK_PERIOD_MS;
        playback_stats.playback_time_ms += (end_time - start_time);
        
        heap_caps_free(convert_buffer);
        
    } else if (wav_info.bits_per_sample == 32) {
        // Direct 32-bit playback
        size_t offset = 0;
        uint32_t start_time = xTaskGetTickCount() * portTICK_PERIOD_MS;
        
        while (offset < audio_size && get_playback_state() == AUDIO_PLAYBACK_STATE_PLAYING) {
            size_t chunk_size = (audio_size - offset) > PLAYBACK_CHUNK_SIZE ? 
                                PLAYBACK_CHUNK_SIZE : (audio_size - offset);
            
            // Write to I2S
            size_t bytes_written;
            ret = i2s_driver_write(audio_data + offset, chunk_size, &bytes_written, 1000);
            if (ret != ESP_OK) {
                ESP_LOGE(TAG, "Failed to write to I2S");
                playback_stats.buffer_underruns++;
                break;
            }
            
            offset += chunk_size;
            playback_stats.total_bytes_played += bytes_written;
        }
        
        uint32_t end_time = xTaskGetTickCount() * portTICK_PERIOD_MS;
        playback_stats.playback_time_ms += (end_time - start_time);
        
    } else {
        ESP_LOGE(TAG, "Unsupported bit depth: %d (only 16 and 32 supported)", 
                 wav_info.bits_per_sample);
        i2s_driver_stop();
        i2s_driver_deinit();
        return ESP_ERR_NOT_SUPPORTED;
    }
    
    // Stop I2S to release resources
    i2s_driver_stop();
    
    // Disable XU316 playback mode to stop I2S clock generation
    ESP_LOGI(TAG, "Disabling XU316 I2S clock generation after playback...");
    xu316_enable_playback(false);
    
    playback_stats.files_played++;
    
    ESP_LOGI(TAG, "Playback completed");
    return ESP_OK;
}

/**
 * @brief Async playback task
 */
static void playback_task(void *pvParameters) {
    playback_task_params_t *params = (playback_task_params_t *)pvParameters;
    bool success = false;
    
    ESP_LOGI(TAG, "Async playback task started for: %s", params->file_path);
    
    // Get file size first
    long file_size = filesystem_get_file_size(params->file_path);
    if (file_size <= 0) {
        ESP_LOGE(TAG, "Failed to get file size or file is empty: %s", params->file_path);
        set_playback_state(AUDIO_PLAYBACK_STATE_ERROR);
        if (params->callback != NULL) {
            params->callback(false, params->user_data);
        }
        free(params);
        playback_task_handle = NULL;
        vTaskDelete(NULL);
        return;
    }
    
    // Allocate buffer for file
    uint8_t *file_data = malloc(file_size);
    if (file_data == NULL) {
        ESP_LOGE(TAG, "Failed to allocate %ld bytes for file", file_size);
        set_playback_state(AUDIO_PLAYBACK_STATE_ERROR);
        if (params->callback != NULL) {
            params->callback(false, params->user_data);
        }
        free(params);
        playback_task_handle = NULL;
        vTaskDelete(NULL);
        return;
    }
    
    // Read file from SPIFFS
    int bytes_read = filesystem_read_file(params->file_path, file_data, file_size);
    if (bytes_read > 0) {
        // Play the audio
        esp_err_t ret = playback_wav_data(file_data, bytes_read);
        success = (ret == ESP_OK);
    } else {
        ESP_LOGE(TAG, "Failed to read file: %s", params->file_path);
    }
    
    // Free file data
    free(file_data);
    
    // Update state
    set_playback_state(success ? AUDIO_PLAYBACK_STATE_IDLE : AUDIO_PLAYBACK_STATE_ERROR);
    
    // Call callback if provided
    if (params->callback != NULL) {
        params->callback(success, params->user_data);
    }
    
    // Clean up
    free(params);
    playback_task_handle = NULL;
    
    ESP_LOGI(TAG, "Async playback task finished");
    vTaskDelete(NULL);
}

esp_err_t audio_playback_init(void) {
    if (is_initialized) {
        ESP_LOGW(TAG, "Already initialized");
        return ESP_OK;
    }
    
    ESP_LOGI(TAG, "Initializing audio playback subsystem");
    
    // Create mutex for state protection
    state_mutex = xSemaphoreCreateMutex();
    if (state_mutex == NULL) {
        ESP_LOGE(TAG, "Failed to create state mutex");
        return ESP_ERR_NO_MEM;
    }
    
    // Reset state and statistics
    playback_state = AUDIO_PLAYBACK_STATE_IDLE;
    memset(&playback_stats, 0, sizeof(audio_playback_stats_t));
    playback_task_handle = NULL;
    playback_callback = NULL;
    playback_callback_user_data = NULL;
    
    is_initialized = true;
    ESP_LOGI(TAG, "Audio playback subsystem initialized");
    
    return ESP_OK;
}

esp_err_t audio_playback_deinit(void) {
    if (!is_initialized) {
        ESP_LOGW(TAG, "Not initialized");
        return ESP_ERR_INVALID_STATE;
    }
    
    // Stop any ongoing playback
    if (get_playback_state() == AUDIO_PLAYBACK_STATE_PLAYING) {
        audio_playback_stop();
    }
    
    // Wait for async task to finish
    if (playback_task_handle != NULL) {
        vTaskDelay(pdMS_TO_TICKS(100));  // Give task time to clean up
    }
    
    // Delete mutex
    if (state_mutex != NULL) {
        vSemaphoreDelete(state_mutex);
        state_mutex = NULL;
    }
    
    is_initialized = false;
    ESP_LOGI(TAG, "Audio playback subsystem deinitialized");
    
    return ESP_OK;
}

esp_err_t audio_playback_play_file(const char *file_path) {
    if (!is_initialized) {
        ESP_LOGE(TAG, "Not initialized");
        return ESP_ERR_INVALID_STATE;
    }
    
    if (file_path == NULL) {
        ESP_LOGE(TAG, "File path is NULL");
        return ESP_ERR_INVALID_ARG;
    }
    
    if (get_playback_state() == AUDIO_PLAYBACK_STATE_PLAYING) {
        ESP_LOGE(TAG, "Already playing");
        return ESP_ERR_INVALID_STATE;
    }
    
    ESP_LOGI(TAG, "Playing file: %s", file_path);
    
    // Check if file exists
    if (!filesystem_file_exists(file_path)) {
        ESP_LOGE(TAG, "File not found: %s", file_path);
        return ESP_ERR_NOT_FOUND;
    }
    
    // Get file size
    long file_size = filesystem_get_file_size(file_path);
    if (file_size <= 0) {
        ESP_LOGE(TAG, "Failed to get file size or file is empty: %s", file_path);
        return ESP_ERR_INVALID_SIZE;
    }
    
    // Allocate buffer for file
    uint8_t *file_data = malloc(file_size);
    if (file_data == NULL) {
        ESP_LOGE(TAG, "Failed to allocate %ld bytes for file", file_size);
        return ESP_ERR_NO_MEM;
    }
    
    // Read file from SPIFFS
    int bytes_read = filesystem_read_file(file_path, file_data, file_size);
    if (bytes_read <= 0) {
        ESP_LOGE(TAG, "Failed to read file: %s", file_path);
        free(file_data);
        return ESP_FAIL;
    }
    
    ESP_LOGI(TAG, "File loaded: %d bytes", bytes_read);
    
    // Set state to playing
    set_playback_state(AUDIO_PLAYBACK_STATE_PLAYING);
    
    // Play the audio
    esp_err_t ret = playback_wav_data(file_data, bytes_read);
    
    // Free file data
    free(file_data);
    
    // Update state
    set_playback_state(ret == ESP_OK ? AUDIO_PLAYBACK_STATE_IDLE : AUDIO_PLAYBACK_STATE_ERROR);
    
    return ret;
}

esp_err_t audio_playback_play_file_async(const char *file_path, 
                                          audio_playback_callback_t callback,
                                          void *user_data) {
    if (!is_initialized) {
        ESP_LOGE(TAG, "Not initialized");
        return ESP_ERR_INVALID_STATE;
    }
    
    if (file_path == NULL) {
        ESP_LOGE(TAG, "File path is NULL");
        return ESP_ERR_INVALID_ARG;
    }
    
    if (get_playback_state() == AUDIO_PLAYBACK_STATE_PLAYING) {
        ESP_LOGE(TAG, "Already playing");
        return ESP_ERR_INVALID_STATE;
    }
    
    // Check if file exists
    if (!filesystem_file_exists(file_path)) {
        ESP_LOGE(TAG, "File not found: %s", file_path);
        return ESP_ERR_NOT_FOUND;
    }
    
    // Allocate task parameters
    playback_task_params_t *params = malloc(sizeof(playback_task_params_t));
    if (params == NULL) {
        ESP_LOGE(TAG, "Failed to allocate task parameters");
        return ESP_ERR_NO_MEM;
    }
    
    strncpy(params->file_path, file_path, sizeof(params->file_path) - 1);
    params->file_path[sizeof(params->file_path) - 1] = '\0';
    params->callback = callback;
    params->user_data = user_data;
    
    // Set state to playing
    set_playback_state(AUDIO_PLAYBACK_STATE_PLAYING);
    
    // Create playback task
    BaseType_t task_ret = xTaskCreate(playback_task, "audio_playback", 
                                       PLAYBACK_TASK_STACK, params, 
                                       PLAYBACK_TASK_PRIORITY, &playback_task_handle);
    if (task_ret != pdPASS) {
        ESP_LOGE(TAG, "Failed to create playback task");
        free(params);
        set_playback_state(AUDIO_PLAYBACK_STATE_IDLE);
        return ESP_ERR_NO_MEM;
    }
    
    ESP_LOGI(TAG, "Async playback started for: %s", file_path);
    return ESP_OK;
}

esp_err_t audio_playback_play_buffer(const uint8_t *wav_data, size_t data_size) {
    if (!is_initialized) {
        ESP_LOGE(TAG, "Not initialized");
        return ESP_ERR_INVALID_STATE;
    }
    
    if (wav_data == NULL || data_size == 0) {
        ESP_LOGE(TAG, "Invalid arguments");
        return ESP_ERR_INVALID_ARG;
    }
    
    if (get_playback_state() == AUDIO_PLAYBACK_STATE_PLAYING) {
        ESP_LOGE(TAG, "Already playing");
        return ESP_ERR_INVALID_STATE;
    }
    
    ESP_LOGI(TAG, "Playing buffer: %d bytes", data_size);
    
    // Set state to playing
    set_playback_state(AUDIO_PLAYBACK_STATE_PLAYING);
    
    // Play the audio
    esp_err_t ret = playback_wav_data(wav_data, data_size);
    
    // Update state
    set_playback_state(ret == ESP_OK ? AUDIO_PLAYBACK_STATE_IDLE : AUDIO_PLAYBACK_STATE_ERROR);
    
    return ret;
}

esp_err_t audio_playback_stop(void) {
    if (!is_initialized) {
        ESP_LOGE(TAG, "Not initialized");
        return ESP_ERR_INVALID_STATE;
    }
    
    audio_playback_state_t state = get_playback_state();
    if (state != AUDIO_PLAYBACK_STATE_PLAYING && state != AUDIO_PLAYBACK_STATE_PAUSED) {
        ESP_LOGW(TAG, "Not playing");
        return ESP_ERR_INVALID_STATE;
    }
    
    ESP_LOGI(TAG, "Stopping playback");
    
    // Set state to idle (this will break the playback loop)
    set_playback_state(AUDIO_PLAYBACK_STATE_IDLE);
    
    // Stop I2S and clear buffers
    i2s_driver_stop();
    i2s_driver_clear_buffer();
    
    return ESP_OK;
}

esp_err_t audio_playback_pause(void) {
    if (!is_initialized) {
        ESP_LOGE(TAG, "Not initialized");
        return ESP_ERR_INVALID_STATE;
    }
    
    if (get_playback_state() != AUDIO_PLAYBACK_STATE_PLAYING) {
        ESP_LOGW(TAG, "Not playing");
        return ESP_ERR_INVALID_STATE;
    }
    
    ESP_LOGI(TAG, "Pausing playback");
    
    set_playback_state(AUDIO_PLAYBACK_STATE_PAUSED);
    i2s_driver_stop();
    
    return ESP_OK;
}

esp_err_t audio_playback_resume(void) {
    if (!is_initialized) {
        ESP_LOGE(TAG, "Not initialized");
        return ESP_ERR_INVALID_STATE;
    }
    
    if (get_playback_state() != AUDIO_PLAYBACK_STATE_PAUSED) {
        ESP_LOGW(TAG, "Not paused");
        return ESP_ERR_INVALID_STATE;
    }
    
    ESP_LOGI(TAG, "Resuming playback");
    
    set_playback_state(AUDIO_PLAYBACK_STATE_PLAYING);
    i2s_driver_start();
    
    return ESP_OK;
}

audio_playback_state_t audio_playback_get_state(void) {
    return get_playback_state();
}

bool audio_playback_is_playing(void) {
    return get_playback_state() == AUDIO_PLAYBACK_STATE_PLAYING;
}

esp_err_t audio_playback_get_stats(audio_playback_stats_t *stats) {
    if (stats == NULL) {
        ESP_LOGE(TAG, "Stats pointer is NULL");
        return ESP_ERR_INVALID_ARG;
    }
    
    if (state_mutex != NULL) {
        xSemaphoreTake(state_mutex, portMAX_DELAY);
        memcpy(stats, &playback_stats, sizeof(audio_playback_stats_t));
        xSemaphoreGive(state_mutex);
    } else {
        memcpy(stats, &playback_stats, sizeof(audio_playback_stats_t));
    }
    
    return ESP_OK;
}

void audio_playback_reset_stats(void) {
    if (state_mutex != NULL) {
        xSemaphoreTake(state_mutex, portMAX_DELAY);
        memset(&playback_stats, 0, sizeof(audio_playback_stats_t));
        xSemaphoreGive(state_mutex);
    } else {
        memset(&playback_stats, 0, sizeof(audio_playback_stats_t));
    }
    
    ESP_LOGI(TAG, "Statistics reset");
}

esp_err_t audio_playback_set_volume(uint8_t volume) {
    return aic3204_set_volume(volume);
}

/**
 * @brief Calculate RMS energy of an audio chunk (32-bit stereo)
 *
 * @param data Pointer to audio data (32-bit samples)
 * @param num_samples Number of samples (not bytes)
 * @return uint32_t RMS energy value
 */
static uint32_t calculate_rms_energy(const int32_t *data, size_t num_samples) {
    if (data == NULL || num_samples == 0) {
        return 0;
    }

    uint64_t sum = 0;
    for (size_t i = 0; i < num_samples; i++) {
        int64_t sample = data[i];
        sum += (sample * sample) >> 16;  // Scale down to prevent overflow
    }

    uint32_t mean = (uint32_t)(sum / num_samples);
    return mean;  // Return mean square (RMS without sqrt for efficiency)
}

esp_err_t audio_record_sync(uint8_t *buffer, size_t buffer_size, uint32_t duration_ms, size_t *bytes_recorded) {
    if (!is_initialized) {
        ESP_LOGE(TAG, "Not initialized");
        return ESP_ERR_INVALID_STATE;
    }
    
    if (buffer == NULL || buffer_size == 0 || bytes_recorded == NULL) {
        ESP_LOGE(TAG, "Invalid arguments");
        return ESP_ERR_INVALID_ARG;
    }
    
    if (get_playback_state() != AUDIO_PLAYBACK_STATE_IDLE) {
        ESP_LOGE(TAG, "Audio system busy");
        return ESP_ERR_INVALID_STATE;
    }
    
    set_playback_state(AUDIO_PLAYBACK_STATE_RECORDING);
    ESP_LOGI(TAG, "Starting recording: %lu ms", duration_ms);

    // NOTE: XU316 microphone I2S output is always active - no need to enable playback mode
    // The playback mode (command 0x90) is for speaker loopback/AEC, not microphone output
    ESP_LOGI(TAG, "XU316 microphone I2S is always active at 48kHz");

    // Configure I2S for recording (32-bit stereo, match board sample rate)
    esp_err_t ret;
    i2s_driver_config_t i2s_cfg = I2S_DRIVER_DEFAULT_CONFIG();
    i2s_cfg.sample_rate = AUDIO_SAMPLE_RATE;  // 48kHz (matches XU316 firmware)
    i2s_cfg.channels = 2;
    i2s_cfg.bits_per_sample = 32;
    i2s_cfg.direction = I2S_DIR_RX;
    i2s_cfg.role = I2S_ROLE_SLAVE;  // XU316 provides BCLK/WS
    // Increase DMA buffers for 48kHz to prevent overflow
    i2s_cfg.dma_buffer_count = 8;
    i2s_cfg.dma_buffer_size = 512;
    
    ret = i2s_driver_init(&i2s_cfg);
    if (ret != ESP_OK) {
        set_playback_state(AUDIO_PLAYBACK_STATE_IDLE);
        ESP_LOGE(TAG, "Failed to initialize I2S for recording: %s", esp_err_to_name(ret));
        return ret;
    }

    ret = i2s_driver_start();
    if (ret != ESP_OK) {
        i2s_driver_deinit();
        set_playback_state(AUDIO_PLAYBACK_STATE_IDLE);
        ESP_LOGE(TAG, "Failed to start I2S for recording: %s", esp_err_to_name(ret));
        return ret;
    }

    // Give more time for I2S slave to synchronize with XU316 clocks
    ESP_LOGI(TAG, "Waiting for I2S slave to synchronize with XU316 clocks...");
    vTaskDelay(pdMS_TO_TICKS(200));

    // VAD state tracking
    typedef enum {
        VAD_STATE_WAITING_FOR_SPEECH,   // Waiting for initial speech detection
        VAD_STATE_RECORDING_SPEECH,      // Recording active speech
        VAD_STATE_SILENCE_DETECTED       // Silence after speech, stop recording
    } vad_state_t;

    vad_state_t vad_state = VAD_STATE_WAITING_FOR_SPEECH;
    size_t total_read = 0;
    uint32_t start_time = xTaskGetTickCount() * portTICK_PERIOD_MS;
    uint32_t speech_start_time = 0;
    uint32_t silence_start_time = 0;
    uint32_t timeout_ms = duration_ms + 1000; // Allow extra time for overhead/sync
    int consecutive_timeouts = 0;
    int consecutive_silence_chunks = 0;
    int successful_reads = 0;

    ESP_LOGI(TAG, "Beginning VAD-enabled recording, max duration: %lu ms", duration_ms);
    ESP_LOGI(TAG, "VAD config - Energy threshold: %d, Min speech: %d ms, Silence timeout: %d ms",
             VAD_ENERGY_THRESHOLD, VAD_MIN_SPEECH_DURATION_MS, VAD_SILENCE_TIMEOUT_MS);

    while ((xTaskGetTickCount() * portTICK_PERIOD_MS - start_time) < timeout_ms &&
           total_read < buffer_size &&
           vad_state != VAD_STATE_SILENCE_DETECTED) {

        size_t chunk_size = (buffer_size - total_read) > PLAYBACK_CHUNK_SIZE ?
                            PLAYBACK_CHUNK_SIZE : (buffer_size - total_read);

        size_t bytes_read = 0;
        ret = i2s_driver_read(buffer + total_read, chunk_size, &bytes_read, 500);

        if (ret == ESP_OK && bytes_read > 0) {
            total_read += bytes_read;
            successful_reads++;
            consecutive_timeouts = 0;

            // Calculate energy for VAD
            size_t num_samples = bytes_read / sizeof(int32_t);
            uint32_t energy = calculate_rms_energy((const int32_t *)(buffer + total_read - bytes_read), num_samples);

            uint32_t current_time = xTaskGetTickCount() * portTICK_PERIOD_MS;

            // VAD state machine
            switch (vad_state) {
                case VAD_STATE_WAITING_FOR_SPEECH:
                    if (energy > VAD_ENERGY_THRESHOLD) {
                        vad_state = VAD_STATE_RECORDING_SPEECH;
                        speech_start_time = current_time;
                        consecutive_silence_chunks = 0;
                        ESP_LOGI(TAG, "Speech detected! Energy: %lu (threshold: %d)",
                                 energy, VAD_ENERGY_THRESHOLD);
                    }
                    break;

                case VAD_STATE_RECORDING_SPEECH:
                    if (energy > VAD_ENERGY_THRESHOLD) {
                        // Speech still active, reset silence counter
                        consecutive_silence_chunks = 0;
                        silence_start_time = 0;
                    } else {
                        // Low energy detected
                        consecutive_silence_chunks++;

                        if (silence_start_time == 0) {
                            silence_start_time = current_time;
                        }

                        // Check if we've been recording speech long enough
                        uint32_t speech_duration = current_time - speech_start_time;
                        uint32_t silence_duration = current_time - silence_start_time;

                        if (speech_duration >= VAD_MIN_SPEECH_DURATION_MS) {
                            // We've recorded enough speech, check silence duration
                            if (silence_duration >= VAD_SILENCE_TIMEOUT_MS ||
                                consecutive_silence_chunks >= VAD_SILENCE_CHUNK_COUNT) {
                                vad_state = VAD_STATE_SILENCE_DETECTED;
                                ESP_LOGI(TAG, "Silence detected after %lu ms of speech, stopping recording",
                                         speech_duration);
                            }
                        }
                    }

                    if ((successful_reads % 20) == 0) {  // Log every 20 chunks
                        ESP_LOGI(TAG, "Recording... Total: %d bytes, Energy: %lu, State: %s",
                                 total_read, energy,
                                 vad_state == VAD_STATE_RECORDING_SPEECH ? "SPEECH" : "SILENCE");
                    }
                    break;

                case VAD_STATE_SILENCE_DETECTED:
                    // Should not reach here due to while loop condition
                    break;
            }

        } else if (ret == ESP_ERR_TIMEOUT || bytes_read == 0) {
            consecutive_timeouts++;
            if (consecutive_timeouts == 1 || (consecutive_timeouts % 10) == 0) {
                ESP_LOGW(TAG, "Timeout %d: %d bytes read. Total: %d/%d",
                         consecutive_timeouts, bytes_read, total_read, buffer_size);
            }
            if (consecutive_timeouts > 5) {
                ESP_LOGE(TAG, "Too many consecutive timeouts, aborting");
                break;
            }
        } else {
            ESP_LOGE(TAG, "I2S read failed: %s", esp_err_to_name(ret));
            break;
        }
    }

    const char *stop_reason = "unknown";
    if (vad_state == VAD_STATE_SILENCE_DETECTED) {
        stop_reason = "silence detected";
    } else if (total_read >= buffer_size) {
        stop_reason = "buffer full";
    } else if ((xTaskGetTickCount() * portTICK_PERIOD_MS - start_time) >= timeout_ms) {
        stop_reason = "timeout";
    }

    ESP_LOGI(TAG, "Recording stopped: %s, %d successful reads, %d bytes total",
             stop_reason, successful_reads, total_read);
    
    *bytes_recorded = total_read;
    if (total_read < buffer_size) {
        ESP_LOGW(TAG, "Recording partial: %d/%d bytes", total_read, buffer_size);
    } else {
        ESP_LOGI(TAG, "Recording completed: %d bytes", total_read);
    }
    
    // Stop I2S to release resources
    i2s_driver_stop();

    // NOTE: Don't disable XU316 playback mode - microphone I2S is always active
    ESP_LOGI(TAG, "Recording stopped, I2S driver stopped");

    set_playback_state(AUDIO_PLAYBACK_STATE_IDLE);
    return ESP_OK;
}

esp_err_t audio_playback_buffer_sync(const uint8_t *buffer, size_t buffer_size) {
    if (!is_initialized) {
        ESP_LOGE(TAG, "Not initialized");
        return ESP_ERR_INVALID_STATE;
    }
    
    if (buffer == NULL || buffer_size == 0) {
        ESP_LOGE(TAG, "Invalid arguments");
        return ESP_ERR_INVALID_ARG;
    }
    
    if (get_playback_state() != AUDIO_PLAYBACK_STATE_IDLE) {
        ESP_LOGE(TAG, "Audio system busy");
        return ESP_ERR_INVALID_STATE;
    }
    
    set_playback_state(AUDIO_PLAYBACK_STATE_PLAYING);
    ESP_LOGI(TAG, "Playing buffer sync: %d bytes", buffer_size);
    
    // Enable XU316 playback mode to generate I2S clocks (BCLK/WS)
    ESP_LOGI(TAG, "Enabling XU316 I2S clock generation for buffer playback...");
    
    // Ensure PA is enabled
    xu316_enable_pa(true);
    
    esp_err_t ret = xu316_enable_playback(true);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Failed to enable XU316 playback mode: %s", esp_err_to_name(ret));
    }
    
    // Small delay to let XU316 start clock generation
    vTaskDelay(pdMS_TO_TICKS(100));
    
    // Configure I2S for playback (32-bit stereo, match board sample rate)
    i2s_driver_config_t i2s_cfg = I2S_DRIVER_DEFAULT_CONFIG();
    i2s_cfg.sample_rate = AUDIO_SAMPLE_RATE;  // 48kHz (matches XU316 firmware)
    i2s_cfg.channels = 2;
    i2s_cfg.bits_per_sample = 32;
    i2s_cfg.direction = I2S_DIR_TX;
    
    ret = i2s_driver_init(&i2s_cfg);
    if (ret != ESP_OK) {
        xu316_enable_playback(false);
        set_playback_state(AUDIO_PLAYBACK_STATE_IDLE);
        return ret;
    }
    
    ret = i2s_driver_start();
    if (ret != ESP_OK) {
        i2s_driver_deinit();
        xu316_enable_playback(false);
        set_playback_state(AUDIO_PLAYBACK_STATE_IDLE);
        return ret;
    }
    
    size_t offset = 0;
    while (offset < buffer_size) {
        size_t chunk_size = (buffer_size - offset) > PLAYBACK_CHUNK_SIZE ? 
                            PLAYBACK_CHUNK_SIZE : (buffer_size - offset);
        
        size_t bytes_written;
        ret = i2s_driver_write(buffer + offset, chunk_size, &bytes_written, 1000);
        
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "I2S write failed: %s", esp_err_to_name(ret));
            break;
        }
        
        offset += bytes_written;
    }
    
    ESP_LOGI(TAG, "Playback completed: %d bytes played", offset);
    
    // Stop I2S to release resources
    i2s_driver_stop();
    
    // Disable XU316 playback mode to stop I2S clock generation
    ESP_LOGI(TAG, "Disabling XU316 I2S clock generation after buffer playback...");
    xu316_enable_playback(false);
    
    set_playback_state(AUDIO_PLAYBACK_STATE_IDLE);
    return ESP_OK;
}
