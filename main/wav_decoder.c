/**
 * @file wav_decoder.c
 * @brief WAV file format parser implementation
 */

#include "wav_decoder.h"
#include <string.h>
#include "esp_log.h"

static const char *TAG = "wav_decoder";

// WAV file format constants
#define WAV_HEADER_SIZE         44
#define WAV_RIFF_MAGIC          "RIFF"
#define WAV_WAVE_MAGIC          "WAVE"
#define WAV_FMT_MAGIC           "fmt "
#define WAV_DATA_MAGIC          "data"
#define WAV_FORMAT_PCM          1

/**
 * @brief Check if buffer contains valid RIFF/WAVE header
 */
static bool is_valid_wav_header(const wav_header_t *header) {
    if (memcmp(header->riff_header, WAV_RIFF_MAGIC, 4) != 0) {
        ESP_LOGE(TAG, "Invalid RIFF header");
        return false;
    }
    
    if (memcmp(header->wave_header, WAV_WAVE_MAGIC, 4) != 0) {
        ESP_LOGE(TAG, "Invalid WAVE header");
        return false;
    }
    
    if (memcmp(header->fmt_header, WAV_FMT_MAGIC, 4) != 0) {
        ESP_LOGE(TAG, "Invalid fmt header");
        return false;
    }
    
    if (memcmp(header->data_header, WAV_DATA_MAGIC, 4) != 0) {
        ESP_LOGE(TAG, "Invalid data header");
        return false;
    }
    
    if (header->audio_format != WAV_FORMAT_PCM) {
        ESP_LOGE(TAG, "Unsupported audio format: %d (only PCM supported)", header->audio_format);
        return false;
    }
    
    return true;
}

esp_err_t wav_decoder_parse_header(const uint8_t *buffer, size_t buffer_size, wav_info_t *wav_info) {
    if (buffer == NULL || wav_info == NULL) {
        ESP_LOGE(TAG, "Invalid arguments");
        return ESP_ERR_INVALID_ARG;
    }
    
    if (buffer_size < WAV_HEADER_SIZE) {
        ESP_LOGE(TAG, "Buffer too small: %d bytes (need at least %d)", buffer_size, WAV_HEADER_SIZE);
        return ESP_ERR_INVALID_SIZE;
    }
    
    // Cast buffer to WAV header structure
    const wav_header_t *header = (const wav_header_t *)buffer;
    
    // Validate header
    if (!is_valid_wav_header(header)) {
        wav_info->is_valid = false;
        return ESP_ERR_NOT_SUPPORTED;
    }
    
    // Extract information
    wav_info->sample_rate = header->sample_rate;
    wav_info->num_channels = header->num_channels;
    wav_info->bits_per_sample = header->bits_per_sample;
    wav_info->data_size = header->data_bytes;
    
    // Calculate derived values
    uint32_t bytes_per_sample = (header->bits_per_sample / 8) * header->num_channels;
    wav_info->num_samples = header->data_bytes / bytes_per_sample;
    wav_info->duration_ms = (wav_info->num_samples * 1000) / header->sample_rate;
    wav_info->is_valid = true;
    
    ESP_LOGI(TAG, "WAV file parsed successfully:");
    ESP_LOGI(TAG, "  Sample rate: %lu Hz", wav_info->sample_rate);
    ESP_LOGI(TAG, "  Channels: %d", wav_info->num_channels);
    ESP_LOGI(TAG, "  Bits per sample: %d", wav_info->bits_per_sample);
    ESP_LOGI(TAG, "  Data size: %lu bytes", wav_info->data_size);
    ESP_LOGI(TAG, "  Duration: %lu ms", wav_info->duration_ms);
    
    return ESP_OK;
}

esp_err_t wav_decoder_get_data(const uint8_t *buffer, size_t buffer_size, 
                                const uint8_t **data_ptr, uint32_t *data_size) {
    if (buffer == NULL || data_ptr == NULL || data_size == NULL) {
        ESP_LOGE(TAG, "Invalid arguments");
        return ESP_ERR_INVALID_ARG;
    }
    
    if (buffer_size < WAV_HEADER_SIZE) {
        ESP_LOGE(TAG, "Buffer too small");
        return ESP_ERR_INVALID_SIZE;
    }
    
    const wav_header_t *header = (const wav_header_t *)buffer;
    
    // Validate header
    if (!is_valid_wav_header(header)) {
        return ESP_ERR_NOT_SUPPORTED;
    }
    
    // Check if buffer contains all audio data
    if (buffer_size < WAV_HEADER_SIZE + header->data_bytes) {
        ESP_LOGE(TAG, "Buffer doesn't contain complete audio data");
        return ESP_ERR_INVALID_SIZE;
    }
    
    // Set pointers
    *data_ptr = buffer + WAV_HEADER_SIZE;
    *data_size = header->data_bytes;
    
    return ESP_OK;
}

bool wav_decoder_validate(const uint8_t *buffer, size_t buffer_size) {
    if (buffer == NULL || buffer_size < WAV_HEADER_SIZE) {
        return false;
    }
    
    const wav_header_t *header = (const wav_header_t *)buffer;
    return is_valid_wav_header(header);
}

void wav_decoder_print_info(const wav_info_t *wav_info) {
    if (wav_info == NULL) {
        ESP_LOGE(TAG, "NULL wav_info pointer");
        return;
    }
    
    if (!wav_info->is_valid) {
        ESP_LOGW(TAG, "WAV file is invalid");
        return;
    }
    
    ESP_LOGI(TAG, "=== WAV File Information ===");
    ESP_LOGI(TAG, "Sample Rate:     %lu Hz", wav_info->sample_rate);
    ESP_LOGI(TAG, "Channels:        %d", wav_info->num_channels);
    ESP_LOGI(TAG, "Bits per Sample: %d", wav_info->bits_per_sample);
    ESP_LOGI(TAG, "Data Size:       %lu bytes", wav_info->data_size);
    ESP_LOGI(TAG, "Total Samples:   %lu", wav_info->num_samples);
    ESP_LOGI(TAG, "Duration:        %lu.%03lu seconds", 
             wav_info->duration_ms / 1000, wav_info->duration_ms % 1000);
    ESP_LOGI(TAG, "===========================");
}

void wav_decoder_convert_16_to_32(const int16_t *src_16bit, int32_t *dst_32bit, size_t num_samples) {
    if (src_16bit == NULL || dst_32bit == NULL) {
        ESP_LOGE(TAG, "NULL pointer in convert_16_to_32");
        return;
    }
    
    for (size_t i = 0; i < num_samples; i++) {
        // Convert 16-bit sample to 32-bit by left-shifting 16 bits
        // This maintains the audio quality and proper amplitude
        dst_32bit[i] = ((int32_t)src_16bit[i]) << 16;
    }
}
