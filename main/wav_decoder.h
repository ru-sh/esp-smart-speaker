/**
 * @file wav_decoder.h
 * @brief WAV file format parser for audio playback
 * 
 * This module provides functionality to parse WAV file headers and
 * extract audio data for playback. Supports standard PCM WAV format.
 */

#ifndef WAV_DECODER_H
#define WAV_DECODER_H

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief WAV file header structure (44 bytes for PCM format)
 */
typedef struct {
    // RIFF Header
    char riff_header[4];        // "RIFF"
    uint32_t wav_size;          // File size - 8
    char wave_header[4];        // "WAVE"
    
    // Format Chunk
    char fmt_header[4];         // "fmt "
    uint32_t fmt_chunk_size;    // Size of format chunk (16 for PCM)
    uint16_t audio_format;      // Audio format (1 = PCM)
    uint16_t num_channels;      // Number of channels (1=Mono, 2=Stereo)
    uint32_t sample_rate;       // Sample rate (e.g., 16000, 44100)
    uint32_t byte_rate;         // Byte rate = sample_rate * num_channels * bits_per_sample/8
    uint16_t block_align;       // Block align = num_channels * bits_per_sample/8
    uint16_t bits_per_sample;   // Bits per sample (8, 16, 24, 32)
    
    // Data Chunk
    char data_header[4];        // "data"
    uint32_t data_bytes;        // Size of audio data
} wav_header_t;

/**
 * @brief WAV file information structure
 */
typedef struct {
    uint32_t sample_rate;       // Sample rate in Hz
    uint16_t num_channels;      // Number of channels
    uint16_t bits_per_sample;   // Bits per sample
    uint32_t data_size;         // Size of audio data in bytes
    uint32_t data_offset;       // Offset to audio data in buffer
    uint32_t num_samples;       // Total number of samples
    uint32_t duration_ms;       // Duration in milliseconds
    bool is_valid;              // Whether the WAV file is valid
} wav_info_t;

/**
 * @brief Parse WAV file header from buffer
 * 
 * @param[in] buffer Pointer to buffer containing WAV file data
 * @param[in] buffer_size Size of the buffer
 * @param[out] wav_info Pointer to structure to store parsed information
 * 
 * @return
 *     - ESP_OK on success
 *     - ESP_ERR_INVALID_ARG if buffer or wav_info is NULL
 *     - ESP_ERR_INVALID_SIZE if buffer is too small
 *     - ESP_ERR_NOT_SUPPORTED if WAV format is not supported
 */
esp_err_t wav_decoder_parse_header(const uint8_t *buffer, size_t buffer_size, wav_info_t *wav_info);

/**
 * @brief Get pointer to audio data in WAV file buffer
 * 
 * @param[in] buffer Pointer to buffer containing WAV file data
 * @param[in] buffer_size Size of the buffer
 * @param[out] data_ptr Pointer to store the address of audio data
 * @param[out] data_size Pointer to store the size of audio data
 * 
 * @return
 *     - ESP_OK on success
 *     - ESP_ERR_INVALID_ARG if any pointer is NULL
 *     - ESP_ERR_INVALID_SIZE if buffer is too small
 */
esp_err_t wav_decoder_get_data(const uint8_t *buffer, size_t buffer_size, 
                                const uint8_t **data_ptr, uint32_t *data_size);

/**
 * @brief Validate WAV file format
 * 
 * @param[in] buffer Pointer to buffer containing WAV file data
 * @param[in] buffer_size Size of the buffer
 * 
 * @return
 *     - true if WAV file is valid
 *     - false if WAV file is invalid
 */
bool wav_decoder_validate(const uint8_t *buffer, size_t buffer_size);

/**
 * @brief Print WAV file information to console
 * 
 * @param[in] wav_info Pointer to WAV information structure
 */
void wav_decoder_print_info(const wav_info_t *wav_info);

/**
 * @brief Convert 16-bit samples to 32-bit for I2S output
 * 
 * This function converts 16-bit PCM samples to 32-bit format required
 * by the I2S driver when configured for 32-bit data width.
 * 
 * @param[in] src_16bit Source buffer with 16-bit samples
 * @param[out] dst_32bit Destination buffer for 32-bit samples
 * @param[in] num_samples Number of samples to convert
 */
void wav_decoder_convert_16_to_32(const int16_t *src_16bit, int32_t *dst_32bit, size_t num_samples);

#ifdef __cplusplus
}
#endif

#endif // WAV_DECODER_H
