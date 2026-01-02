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
#define WAV_FORMAT_EXTENSIBLE   0xFFFE  // 65534
#define WAV_MIN_HEADER_SIZE     12  // Minimum: RIFF + size + WAVE

// GUID for PCM in WAVE_FORMAT_EXTENSIBLE
static const uint8_t KSDATAFORMAT_SUBTYPE_PCM[16] = {
    0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0x00,
    0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71
};

/**
 * @brief Find a chunk in the WAV file
 *
 * @param buffer Buffer containing WAV data
 * @param buffer_size Size of the buffer
 * @param chunk_id 4-character chunk identifier (e.g., "fmt ", "data")
 * @param chunk_offset Output: offset to chunk data (after chunk header)
 * @param chunk_size Output: size of chunk data
 * @return true if chunk found, false otherwise
 */
static bool find_chunk(const uint8_t *buffer, size_t buffer_size,
                       const char *chunk_id, size_t *chunk_offset, uint32_t *chunk_size) {
    // Start after RIFF header (12 bytes: "RIFF" + size + "WAVE")
    size_t offset = 12;
    
    while (offset + 8 <= buffer_size) {  // Need at least 8 bytes for chunk header
        const char *current_id = (const char *)(buffer + offset);
        uint32_t current_size = *(const uint32_t *)(buffer + offset + 4);
        
        if (memcmp(current_id, chunk_id, 4) == 0) {
            *chunk_offset = offset + 8;  // Skip chunk ID and size
            *chunk_size = current_size;
            return true;
        }
        
        // Move to next chunk (align to even boundary)
        offset += 8 + current_size;
        if (current_size & 1) {
            offset++;  // WAV chunks are word-aligned
        }
    }
    
    return false;
}

/**
 * @brief Check if buffer contains valid RIFF/WAVE header
 */
static bool is_valid_riff_wave(const uint8_t *buffer, size_t buffer_size) {
    if (buffer_size < WAV_MIN_HEADER_SIZE) {
        ESP_LOGE(TAG, "Buffer too small for RIFF/WAVE header");
        return false;
    }
    
    if (memcmp(buffer, WAV_RIFF_MAGIC, 4) != 0) {
        ESP_LOGE(TAG, "Invalid RIFF header");
        return false;
    }
    
    if (memcmp(buffer + 8, WAV_WAVE_MAGIC, 4) != 0) {
        ESP_LOGE(TAG, "Invalid WAVE header");
        return false;
    }
    
    return true;
}

esp_err_t wav_decoder_parse_header(const uint8_t *buffer, size_t buffer_size, wav_info_t *wav_info) {
    if (buffer == NULL || wav_info == NULL) {
        ESP_LOGE(TAG, "Invalid arguments");
        return ESP_ERR_INVALID_ARG;
    }
    
    // Initialize output structure
    memset(wav_info, 0, sizeof(wav_info_t));
    wav_info->is_valid = false;
    
    // Validate RIFF/WAVE header
    if (!is_valid_riff_wave(buffer, buffer_size)) {
        return ESP_ERR_NOT_SUPPORTED;
    }
    
    // Find format chunk
    size_t fmt_offset;
    uint32_t fmt_size;
    if (!find_chunk(buffer, buffer_size, WAV_FMT_MAGIC, &fmt_offset, &fmt_size)) {
        ESP_LOGE(TAG, "Format chunk not found");
        return ESP_ERR_NOT_SUPPORTED;
    }
    
    if (fmt_size < 16) {
        ESP_LOGE(TAG, "Format chunk too small: %lu bytes", fmt_size);
        return ESP_ERR_INVALID_SIZE;
    }
    
    // Parse format chunk
    const uint8_t *fmt_data = buffer + fmt_offset;
    uint16_t audio_format = *(const uint16_t *)(fmt_data + 0);
    uint16_t num_channels = *(const uint16_t *)(fmt_data + 2);
    uint32_t sample_rate = *(const uint32_t *)(fmt_data + 4);
    uint16_t bits_per_sample = *(const uint16_t *)(fmt_data + 14);
    
    // Validate format
    if (audio_format == WAV_FORMAT_EXTENSIBLE) {
        // WAVE_FORMAT_EXTENSIBLE - check if it's actually PCM
        if (fmt_size < 40) {
            ESP_LOGE(TAG, "WAVE_FORMAT_EXTENSIBLE chunk too small: %lu bytes", fmt_size);
            return ESP_ERR_INVALID_SIZE;
        }
        
        // The SubFormat GUID is at offset 24 in the format chunk
        const uint8_t *subformat_guid = fmt_data + 24;
        
        // Check if it's PCM
        if (memcmp(subformat_guid, KSDATAFORMAT_SUBTYPE_PCM, 16) != 0) {
            ESP_LOGE(TAG, "WAVE_FORMAT_EXTENSIBLE with non-PCM subformat not supported");
            return ESP_ERR_NOT_SUPPORTED;
        }
        
        ESP_LOGI(TAG, "Detected WAVE_FORMAT_EXTENSIBLE with PCM subformat");
        
    } else if (audio_format != WAV_FORMAT_PCM) {
        ESP_LOGE(TAG, "Unsupported audio format: %d (only PCM supported)", audio_format);
        return ESP_ERR_NOT_SUPPORTED;
    }
    
    // Find data chunk
    size_t data_offset;
    uint32_t data_size;
    if (!find_chunk(buffer, buffer_size, WAV_DATA_MAGIC, &data_offset, &data_size)) {
        ESP_LOGE(TAG, "Data chunk not found");
        return ESP_ERR_NOT_SUPPORTED;
    }
    
    // Store data offset for later use
    wav_info->data_offset = data_offset;
    
    // Extract information
    wav_info->sample_rate = sample_rate;
    wav_info->num_channels = num_channels;
    wav_info->bits_per_sample = bits_per_sample;
    wav_info->data_size = data_size;
    
    // Calculate derived values
    uint32_t bytes_per_sample = (bits_per_sample / 8) * num_channels;
    if (bytes_per_sample == 0) {
        ESP_LOGE(TAG, "Invalid bytes per sample calculation");
        return ESP_ERR_INVALID_SIZE;
    }
    
    wav_info->num_samples = data_size / bytes_per_sample;
    wav_info->duration_ms = (wav_info->num_samples * 1000) / sample_rate;
    wav_info->is_valid = true;
    
    ESP_LOGI(TAG, "WAV file parsed successfully:");
    ESP_LOGI(TAG, "  Sample rate: %lu Hz", wav_info->sample_rate);
    ESP_LOGI(TAG, "  Channels: %d", wav_info->num_channels);
    ESP_LOGI(TAG, "  Bits per sample: %d", wav_info->bits_per_sample);
    ESP_LOGI(TAG, "  Data size: %lu bytes", wav_info->data_size);
    ESP_LOGI(TAG, "  Data offset: %lu bytes", wav_info->data_offset);
    ESP_LOGI(TAG, "  Duration: %lu ms", wav_info->duration_ms);
    
    return ESP_OK;
}

esp_err_t wav_decoder_get_data(const uint8_t *buffer, size_t buffer_size,
                                const uint8_t **data_ptr, uint32_t *data_size) {
    if (buffer == NULL || data_ptr == NULL || data_size == NULL) {
        ESP_LOGE(TAG, "Invalid arguments");
        return ESP_ERR_INVALID_ARG;
    }
    
    // Validate RIFF/WAVE header
    if (!is_valid_riff_wave(buffer, buffer_size)) {
        return ESP_ERR_NOT_SUPPORTED;
    }
    
    // Find data chunk
    size_t data_offset;
    uint32_t chunk_size;
    if (!find_chunk(buffer, buffer_size, WAV_DATA_MAGIC, &data_offset, &chunk_size)) {
        ESP_LOGE(TAG, "Data chunk not found");
        return ESP_ERR_NOT_SUPPORTED;
    }
    
    // Check if buffer contains all audio data
    if (buffer_size < data_offset + chunk_size) {
        ESP_LOGE(TAG, "Buffer doesn't contain complete audio data");
        return ESP_ERR_INVALID_SIZE;
    }
    
    // Set pointers
    *data_ptr = buffer + data_offset;
    *data_size = chunk_size;
    
    return ESP_OK;
}

bool wav_decoder_validate(const uint8_t *buffer, size_t buffer_size) {
    if (buffer == NULL) {
        return false;
    }
    
    // Validate RIFF/WAVE header
    if (!is_valid_riff_wave(buffer, buffer_size)) {
        return false;
    }
    
    // Check for required chunks
    size_t fmt_offset, data_offset;
    uint32_t fmt_size, data_size;
    
    if (!find_chunk(buffer, buffer_size, WAV_FMT_MAGIC, &fmt_offset, &fmt_size)) {
        return false;
    }
    
    if (!find_chunk(buffer, buffer_size, WAV_DATA_MAGIC, &data_offset, &data_size)) {
        return false;
    }
    
    // Validate format chunk
    if (fmt_size < 16) {
        return false;
    }
    
    const uint8_t *fmt_data = buffer + fmt_offset;
    uint16_t audio_format = *(const uint16_t *)(fmt_data + 0);
    
    if (audio_format == WAV_FORMAT_PCM) {
        return true;
    }
    
    if (audio_format == WAV_FORMAT_EXTENSIBLE) {
        // Check if format chunk is large enough for extensible format
        if (fmt_size < 40) {
            return false;
        }
        
        // Check if it's PCM subformat
        const uint8_t *subformat_guid = fmt_data + 24;
        return (memcmp(subformat_guid, KSDATAFORMAT_SUBTYPE_PCM, 16) == 0);
    }
    
    return false;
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
