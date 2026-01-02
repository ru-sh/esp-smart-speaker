/**
 * @file app_config.h
 * @brief Application-level configuration constants
 */

#ifndef APP_CONFIG_H
#define APP_CONFIG_H

#include "sdkconfig.h"
#include "board_config.h"

#ifdef __cplusplus
extern "C" {
#endif

// ============================================================================
// Application Version
// ============================================================================

#define APP_VERSION_MAJOR    1
#define APP_VERSION_MINOR    0
#define APP_VERSION_PATCH    0
#define APP_VERSION_STRING   "1.0.0"

// ============================================================================
// Audio Configuration (from Kconfig or defaults)
// ============================================================================

#ifndef CONFIG_AUDIO_SAMPLE_RATE
#define CONFIG_AUDIO_SAMPLE_RATE    16000
#endif

#ifndef CONFIG_RECORDING_DURATION_SEC
#define CONFIG_RECORDING_DURATION_SEC    10
#endif

#ifndef CONFIG_WAV_FILE_PATH
#define CONFIG_WAV_FILE_PATH    "/spiffs/notification.wav"
#endif

#ifndef CONFIG_AIC3204_DEFAULT_VOLUME
#define CONFIG_AIC3204_DEFAULT_VOLUME    0x20
#endif

// ============================================================================
// Network Configuration (from Kconfig or defaults)
// ============================================================================

#ifndef CONFIG_TCP_SERVER_IP
#define CONFIG_TCP_SERVER_IP    "192.168.1.100"
#endif

#ifndef CONFIG_TCP_SERVER_PORT
#define CONFIG_TCP_SERVER_PORT    3333
#endif

// ============================================================================
// Audio Buffer Configuration
// ============================================================================

// Recording buffer size (based on max duration)
#define RECORDING_BUFFER_SIZE    (CONFIG_AUDIO_SAMPLE_RATE * \
                                  CONFIG_RECORDING_DURATION_SEC * \
                                  (AUDIO_BITS / 8) * \
                                  AUDIO_CHANNELS)

// Playback buffer size
#define PLAYBACK_BUFFER_SIZE     (16 * 1024)  // 16KB

// I2S DMA buffer configuration
#define I2S_TX_DMA_BUF_COUNT     8
#define I2S_TX_DMA_BUF_LEN       1024

#define I2S_RX_DMA_BUF_COUNT     8
#define I2S_RX_DMA_BUF_LEN       1024

// ============================================================================
// Task Configuration
// ============================================================================

#define AUDIO_PLAYBACK_TASK_PRIORITY    5
#define AUDIO_PLAYBACK_TASK_STACK       4096

#define AUDIO_RECORDING_TASK_PRIORITY   5
#define AUDIO_RECORDING_TASK_STACK      4096

#define NETWORK_TASK_PRIORITY           4
#define NETWORK_TASK_STACK              4096

#define STATE_MACHINE_TASK_PRIORITY     3
#define STATE_MACHINE_TASK_STACK        4096

// ============================================================================
// Timing Configuration
// ============================================================================

#define BUTTON_POLL_INTERVAL_MS         10
#define LED_UPDATE_INTERVAL_MS          20
#define STATE_MACHINE_INTERVAL_MS       10

// Network timeouts
#define TCP_CONNECT_TIMEOUT_MS          5000
#define TCP_SEND_TIMEOUT_MS             10000
#define TCP_RECV_TIMEOUT_MS             5000

// ============================================================================
// Audio Protocol Configuration
// ============================================================================

// Custom protocol header for audio transmission
#define AUDIO_PROTOCOL_MAGIC            0x41554449  // "AUDI"
#define AUDIO_PROTOCOL_VERSION          1

typedef struct {
    uint32_t magic;              // Protocol magic number
    uint32_t version;            // Protocol version
    uint32_t sample_rate;        // Sample rate in Hz
    uint32_t bits_per_sample;    // Bits per sample
    uint32_t channels;           // Number of channels
    uint32_t data_size;          // Size of audio data in bytes
    uint32_t timestamp;          // Timestamp (Unix epoch)
    uint32_t reserved;           // Reserved for future use
} audio_protocol_header_t;

// ============================================================================
// Debug Configuration
// ============================================================================

#ifdef CONFIG_ENABLE_AUDIO_DEBUG
#define AUDIO_DEBUG_ENABLED    1
#else
#define AUDIO_DEBUG_ENABLED    0
#endif

// ============================================================================
// Feature Flags
// ============================================================================

#define FEATURE_AUDIO_PLAYBACK      1
#define FEATURE_AUDIO_RECORDING     1
#define FEATURE_NETWORK_STREAMING   1
#define FEATURE_LED_EFFECTS         1
#define FEATURE_BUTTON_CONTROL      1

// ============================================================================
// Error Handling
// ============================================================================

#define MAX_RETRY_COUNT             3
#define RETRY_DELAY_MS              1000

// ============================================================================
// Memory Management
// ============================================================================

// Use PSRAM for large buffers
#define USE_PSRAM_FOR_AUDIO_BUFFERS    1

#ifdef __cplusplus
}
#endif

#endif // APP_CONFIG_H
