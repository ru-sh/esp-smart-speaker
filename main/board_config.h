/**
 * @file board_config.h
 * @brief Hardware configuration for XIAO ReSpeaker Lite Board
 * 
 * Board: XIAO ReSpeaker Lite (ESP32-S3 + XU316 + AIC3204)
 * - ESP32-S3: Main MCU (8MB Flash, 8MB PSRAM)
 * - XMOS XU316: Audio DSP for microphone processing
 * - TLV320AIC3204: Audio codec for speaker output
 * - WS2812 RGB LED: Status indication
 * - User Button: User interaction
 */

#ifndef BOARD_CONFIG_H
#define BOARD_CONFIG_H

#include "driver/gpio.h"
#include "driver/i2c.h"

#ifdef __cplusplus
extern "C" {
#endif

// ============================================================================
// I2S Configuration (ESP32-S3 as SLAVE, XU316 as MASTER)
// ============================================================================

#define I2S_BCK_PIN          GPIO_NUM_8   // Bit Clock (from XU316)
#define I2S_WS_PIN           GPIO_NUM_7   // Word Select (from XU316)
#define I2S_DATA_OUT_PIN     GPIO_NUM_43  // To AIC3204 (playback)
#define I2S_DATA_IN_PIN      GPIO_NUM_44  // From XU316 (recording)

// ============================================================================
// I2C Configuration (shared bus for both devices)
// ============================================================================

#define I2C_MASTER_NUM       I2C_NUM_0
#define I2C_SDA_PIN          GPIO_NUM_5
#define I2C_SCL_PIN          GPIO_NUM_6
#define I2C_FREQ_HZ          100000
#define I2C_TIMEOUT_MS       1000

// I2C Device Addresses
#define AIC3204_I2C_ADDR     0x18  // TLV320AIC3204 codec
#define XU316_I2C_ADDR       0x42  // XMOS audio processor

// ============================================================================
// User Interface
// ============================================================================

#define RGB_LED_PIN          GPIO_NUM_1   // WS2812 RGB LED
#define USR_BUTTON_PIN       GPIO_NUM_3   // User button (D3 = GPIO3 on XIAO ESP32-S3)

// Button Configuration
#define BUTTON_DEBOUNCE_MS   50
#define BUTTON_LONG_PRESS_MS 1000

// ============================================================================
// Audio Jack Detection
// ============================================================================

// MICDET pin - connected to GND when jack is empty, floating when jack is plugged in
// TODO: Verify this GPIO assignment with hardware documentation
#define AUDIO_JACK_DETECT_PIN GPIO_NUM_10   // MICDET pin for 3.5mm jack detection
#define JACK_DEBOUNCE_MS      100           // Debounce time for jack detection

// ============================================================================
// Audio Parameters
// ============================================================================

// XU316 firmware v1.1.0 outputs 48kHz stereo audio with channel optimization:
//   - Channel 0 (Left):  ASR (Automatic Speech Recognition) optimized
//   - Channel 1 (Right): Micro Wake Word detection optimized
#define AUDIO_SAMPLE_RATE    48000  // 48kHz (matches XU316 firmware v1.1.0)
#define AUDIO_BITS           32     // 32-bit
#define AUDIO_CHANNELS       2      // Stereo (both ASR + Wake Word channels)

// I2S Buffer Configuration
#define I2S_DMA_BUF_COUNT    8
#define I2S_DMA_BUF_LEN      1024

// ============================================================================
// LED Color Definitions
// ============================================================================

#define LED_COLOR_OFF        0x000000
#define LED_COLOR_RED        0xFF0000
#define LED_COLOR_GREEN      0x00FF00
#define LED_COLOR_BLUE       0x0000FF
#define LED_COLOR_YELLOW     0xFFFF00
#define LED_COLOR_CYAN       0x00FFFF
#define LED_COLOR_MAGENTA    0xFF00FF
#define LED_COLOR_WHITE      0xFFFFFF
#define LED_COLOR_ORANGE     0xFF8000

// LED Status Colors
#define LED_STATUS_IDLE      LED_COLOR_GREEN
#define LED_STATUS_PLAYING   LED_COLOR_BLUE
#define LED_STATUS_RECORDING LED_COLOR_RED
#define LED_STATUS_SENDING   LED_COLOR_YELLOW
#define LED_STATUS_ERROR     LED_COLOR_MAGENTA

// ============================================================================
// AIC3204 Volume Levels
// ============================================================================

#define AIC3204_VOL_MIN      0x3F  // Quietest
#define AIC3204_VOL_MAX      0x00  // Loudest
#define AIC3204_VOL_DEFAULT  0x10  // Default volume

// ============================================================================
// Memory Configuration
// ============================================================================

#define AUDIO_BUFFER_SIZE    (16 * 1024)  // 16KB audio buffer
#define MAX_RECORDING_SIZE   (320 * 1024) // 320KB max (20 seconds at 16kHz)

// ============================================================================
// Voice Activity Detection (VAD) Configuration
// ============================================================================

// Energy threshold for voice detection (scale: 0-32767 for 16-bit, adjust for 32-bit)
#define VAD_ENERGY_THRESHOLD       500000     // RMS energy threshold for speech detection

// Minimum speech duration before we start looking for silence (ms)
#define VAD_MIN_SPEECH_DURATION_MS 500        // Must detect speech for 500ms before considering silence

// Silence duration to stop recording after speech detected (ms)
#define VAD_SILENCE_TIMEOUT_MS     2000       // Stop after 2 seconds of silence

// Number of consecutive low-energy chunks to consider as silence
#define VAD_SILENCE_CHUNK_COUNT    10         // ~10 chunks of low energy = silence

// ============================================================================
// SPIFFS Configuration
// ============================================================================

#define SPIFFS_BASE_PATH     "/spiffs"
#define SPIFFS_PARTITION     "storage"
#define SPIFFS_MAX_FILES     5

#ifdef __cplusplus
}
#endif

#endif // BOARD_CONFIG_H
