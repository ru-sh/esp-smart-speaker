# ESP32-S3 Smart Speaker - Complete Implementation Plan
## XIAO ReSpeaker Lite Board

**Project**: Voice Assistant / Smart Speaker  
**Board**: XIAO ReSpeaker Lite (ESP32-S3 + XU316 + AIC3204)  
**Date**: 2026-01-02  
**IDF Version**: ESP-IDF 5.x

---

## Executive Summary

This document provides a complete implementation plan for building a smart speaker application on the XIAO ReSpeaker Lite board. The plan is based on verified hardware specifications extracted from working Arduino examples.

### Hardware Components:
- **ESP32-S3**: Main MCU (8MB Flash, 8MB PSRAM)
- **XMOS XU316**: Audio DSP (I2C: 0x42) - microphone processing
- **TLV320AIC3204**: Audio codec (I2C: 0x18) - speaker output
- **WS2812 RGB LED**: GPIO1 - status indication
- **User Button**: D3 - user interaction

### Project Goals:
1. Store and play WAV files from SPIFFS
2. Record audio from XU316-processed microphones
3. Send recorded audio via TCP to remote server
4. Provide visual feedback via RGB LED
5. Control volume via I2C

---

## 1. Hardware Configuration

### 1.1 Verified GPIO Pin Mapping

```c
// I2S Configuration (ESP32-S3 as SLAVE, XU316 as MASTER)
#define I2S_BCK_PIN          GPIO_NUM_8   // Bit Clock (from XU316)
#define I2S_WS_PIN           GPIO_NUM_7   // Word Select (from XU316)
#define I2S_DATA_OUT_PIN     GPIO_NUM_43  // To AIC3204 (playback)
#define I2S_DATA_IN_PIN      GPIO_NUM_44  // From XU316 (recording)

// I2C Configuration (shared bus for both devices)
#define I2C_SDA_PIN          GPIO_NUM_5
#define I2C_SCL_PIN          GPIO_NUM_6
#define I2C_FREQ_HZ          100000

// I2C Device Addresses
#define AIC3204_I2C_ADDR     0x18  // TLV320AIC3204 codec
#define XU316_I2C_ADDR       0x42  // XMOS audio processor

// User Interface
#define RGB_LED_PIN          GPIO_NUM_1   // WS2812
#define USR_BUTTON_PIN       GPIO_NUM_D3  // User button (map D3)

// Audio Parameters (from examples)
#define AUDIO_SAMPLE_RATE    16000  // 16kHz
#define AUDIO_BITS           32     // 32-bit
#define AUDIO_CHANNELS       2      // Stereo
```

### 1.2 I2C Device Control

**AIC3204 Volume Control (I2C: 0x18)**
```c
// Select Page 1 for volume control
i2c_write_byte(0x18, 0x00, 0x01);

// Set volume (0x00=loudest, 0x3F=quietest)
i2c_write_byte(0x18, 0x10, volume);  // HP Left
i2c_write_byte(0x18, 0x11, volume);  // HP Right
i2c_write_byte(0x18, 0x12, volume);  // Line-out Left
i2c_write_byte(0x18, 0x13, volume);  // Line-out Right
```

**XU316 Control (I2C: 0x42)**
```c
// Mute control (Resource ID: 0xF1, Command: 0x10)
xmos_write_1byte(0xF1, 0x10, mute);  // 0=mute, 1=unmute

// Read VNR value (Resource ID: 0xF1, Command: 0x80)
xmos_read_1byte(0xF1, 0x80, &vnr_value);  // 0-100

// Read mute status (Resource ID: 0xF1, Command: 0x81)
xmos_read_1byte(0xF1, 0x81, &mute_status);  // 1=muted, 0=unmuted

// Read firmware version (Resource ID: 0xF0, Command: 0xD8)
xmos_read_bytes(0xF0, 0xD8, version, 3);  // major.minor.patch
```

### 1.3 I2S Configuration (Slave Mode)

**Critical**: ESP32-S3 operates as I2S **SLAVE** because XU316 provides clocks.

```c
// I2S TX Channel (for playback to AIC3204)
i2s_chan_config_t tx_chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_SLAVE);

i2s_std_config_t tx_std_cfg = {
    .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(16000),
    .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(32, I2S_SLOT_MODE_STEREO),
    .gpio_cfg = {
        .mclk = I2S_GPIO_UNUSED,
        .bclk = I2S_BCK_PIN,
        .ws = I2S_WS_PIN,
        .dout = I2S_DATA_OUT_PIN,
        .din = I2S_GPIO_UNUSED,
        .invert_flags = {0},
    },
};
tx_std_cfg.clk_cfg.clk_src = I2S_CLK_SRC_EXTERNAL;  // XU316 provides clock

// I2S RX Channel (for recording from XU316)
i2s_chan_config_t rx_chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_1, I2S_ROLE_SLAVE);

i2s_std_config_t rx_std_cfg = {
    .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(16000),
    .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(32, I2S_SLOT_MODE_STEREO),
    .gpio_cfg = {
        .mclk = I2S_GPIO_UNUSED,
        .bclk = I2S_BCK_PIN,      // Shared with TX
        .ws = I2S_WS_PIN,          // Shared with TX
        .dout = I2S_GPIO_UNUSED,
        .din = I2S_DATA_IN_PIN,
        .invert_flags = {0},
    },
};
rx_std_cfg.clk_cfg.clk_src = I2S_CLK_SRC_EXTERNAL;  // XU316 provides clock
```

---

## 2. Implementation Phases

### Phase 1: Basic Infrastructure (Week 1)

**Files to Create:**
- `main/board_config.h` - All GPIO and hardware definitions
- `main/filesystem_manager.c/h` - SPIFFS operations
- `main/i2c_manager.c/h` - I2C bus management
- `main/aic3204_driver.c/h` - AIC3204 codec control
- `main/xu316_driver.c/h` - XU316 processor control
- `main/button_handler.c/h` - Button with debouncing
- `main/led_controller.c/h` - WS2812 LED control

**Deliverables:**
- SPIFFS mounted with test WAV file
- I2C communication with both AIC3204 and XU316
- Button press detection
- LED color control

### Phase 2: Audio Playback (Week 2)

**Files to Create:**
- `main/audio_playback.c/h` - Playback management
- `main/wav_decoder.c/h` - WAV file parsing
- `main/i2s_output.c/h` - I2S TX operations

**Deliverables:**
- WAV file plays through speaker
- Volume control works
- Button triggers playback
- LED shows playback status

### Phase 3: Audio Recording (Week 3)

**Files to Create:**
- `main/audio_recording.c/h` - Recording management
- `main/wav_encoder.c/h` - WAV file creation
- `main/i2s_input.c/h` - I2S RX operations

**Deliverables:**
- Record from XU316-processed audio
- Save as WAV in memory
- LED shows recording status
- Configurable duration

### Phase 4: Network Transmission (Week 4)

**Files to Create:**
- `main/audio_tcp_client.c/h` - TCP audio transmission
- `main/network_manager.c/h` - Network state management

**Files to Modify:**
- `main/tcp_client_v4.c` - Add binary data support

**Deliverables:**
- Send recorded audio via TCP
- Custom protocol with metadata
- Error handling and retry
- LED shows transmission status

### Phase 5: Integration (Week 5)

**Files to Create:**
- `main/state_machine.c/h` - Application state management
- `main/app_config.h` - Configuration constants

**Deliverables:**
- Complete workflow integration
- Robust error handling
- Performance optimization
- Full documentation

---

## 3. Configuration Files

### 3.1 Partition Table (`partitions.csv`)

```csv
# Name,   Type, SubType, Offset,  Size,    Flags
nvs,      data, nvs,     0x9000,  0x6000,
phy_init, data, phy,     0xf000,  0x1000,
factory,  app,  factory, 0x10000, 1536K,
storage,  data, spiffs,  ,        1536K,
```

### 3.2 Main CMakeLists.txt

```cmake
idf_component_register(
    SRCS 
        "tcp_client_main.c"
        "tcp_client_v4.c"
        "filesystem_manager.c"
        "i2c_manager.c"
        "aic3204_driver.c"
        "xu316_driver.c"
        "button_handler.c"
        "led_controller.c"
        "audio_playback.c"
        "audio_recording.c"
        "wav_decoder.c"
        "wav_encoder.c"
        "i2s_output.c"
        "i2s_input.c"
        "audio_tcp_client.c"
        "network_manager.c"
        "state_machine.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES 
        nvs_flash 
        esp_netif
        driver
        spiffs
        led_strip
        protocol_examples_common
)
```

### 3.3 sdkconfig.defaults

```ini
# Partition Table
CONFIG_PARTITION_TABLE_CUSTOM=y
CONFIG_PARTITION_TABLE_CUSTOM_FILENAME="partitions.csv"

# PSRAM
CONFIG_ESP32S3_SPIRAM_SUPPORT=y
CONFIG_SPIRAM_MODE_OCT=y
CONFIG_SPIRAM_SPEED_80M=y
CONFIG_SPIRAM=y
CONFIG_SPIRAM_BOOT_INIT=y
CONFIG_SPIRAM_USE_MALLOC=y

# ESP32-S3
CONFIG_ESP32S3_DEFAULT_CPU_FREQ_240=y
CONFIG_ESPTOOLPY_FLASHSIZE_8MB=y

# FreeRTOS
CONFIG_FREERTOS_HZ=1000

# Network
CONFIG_LWIP_MAX_SOCKETS=16

# I2S
CONFIG_I2S_ENABLE_DEBUG_LOG=n

# LED Strip
CONFIG_LED_STRIP_ENABLE=y
```

### 3.4 Kconfig.projbuild

```kconfig
menu "Smart Speaker Configuration"

    config AUDIO_SAMPLE_RATE
        int "Audio Sample Rate (Hz)"
        default 16000
        help
            Sample rate for audio (16000 recommended)

    config RECORDING_DURATION_SEC
        int "Max Recording Duration (seconds)"
        default 10
        range 1 60

    config WAV_FILE_PATH
        string "Default WAV File Path"
        default "/spiffs/notification.wav"

    config AIC3204_DEFAULT_VOLUME
        hex "Default Volume Level"
        default 0x10
        range 0x00 0x3F
        help
            0x00 = loudest, 0x3F = quietest

    config TCP_SERVER_IP
        string "TCP Server IP Address"
        default "192.168.1.100"

    config TCP_SERVER_PORT
        int "TCP Server Port"
        default 3333

endmenu
```

---

## 4. Key Code Examples

### 4.1 Main Application

```c
// main/tcp_client_main.c

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "esp_netif.h"
#include "protocol_examples_common.h"

#include "board_config.h"
#include "filesystem_manager.h"
#include "i2c_manager.h"
#include "aic3204_driver.h"
#include "xu316_driver.h"
#include "button_handler.h"
#include "led_controller.h"
#include "audio_playback.h"
#include "audio_recording.h"
#include "audio_tcp_client.h"
#include "state_machine.h"

static const char *TAG = "smart_speaker";

void app_main(void) {
    ESP_LOGI(TAG, "=== XIAO ReSpeaker Lite Smart Speaker ===");
    
    // Initialize NVS
    ESP_ERROR_CHECK(nvs_flash_init());
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    
    // Initialize filesystem
    ESP_LOGI(TAG, "Initializing SPIFFS...");
    ESP_ERROR_CHECK(filesystem_init());
    
    // Initialize I2C bus
    ESP_LOGI(TAG, "Initializing I2C...");
    ESP_ERROR_CHECK(i2c_manager_init());
    
    // Initialize audio devices
    ESP_LOGI(TAG, "Initializing AIC3204 codec...");
    ESP_ERROR_CHECK(aic3204_init());
    ESP_ERROR_CHECK(aic3204_set_volume(CONFIG_AIC3204_DEFAULT_VOLUME));
    
    ESP_LOGI(TAG, "Initializing XU316 processor...");
    ESP_ERROR_CHECK(xu316_init());
    ESP_ERROR_CHECK(xu316_set_mute(false));  // Unmute
    
    // Initialize UI
    ESP_LOGI(TAG, "Initializing LED...");
    ESP_ERROR_CHECK(led_controller_init(RGB_LED_PIN));
    led_set_color(LED_COLOR_GREEN);  // Ready
    
    ESP_LOGI(TAG, "Initializing button...");
    ESP_ERROR_CHECK(button_handler_init(USR_BUTTON_PIN));
    
    // Initialize audio subsystems
    ESP_LOGI(TAG, "Initializing audio playback...");
    ESP_ERROR_CHECK(audio_playback_init());
    
    ESP_LOGI(TAG, "Initializing audio recording...");
    ESP_ERROR_CHECK(audio_recording_init());
    
    // Connect to Wi-Fi
    ESP_LOGI(TAG, "Connecting to Wi-Fi...");
    ESP_ERROR_CHECK(example_connect());
    
    // Initialize TCP client
    ESP_LOGI(TAG, "Initializing TCP client...");
    ESP_ERROR_CHECK(audio_tcp_init(CONFIG_TCP_SERVER_IP, CONFIG_TCP_SERVER_PORT));
    
    // Start state machine
    ESP_LOGI(TAG, "Starting state machine...");
    state_machine_init();
    
    ESP_LOGI(TAG, "Smart Speaker ready!");
    
    // Main loop
    while (1) {
        state_machine_run();
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}
```

### 4.2 XU316 Driver Example

```c
// main/xu316_driver.c

#include "xu316_driver.h"
#include "i2c_manager.h"
#include "esp_log.h"

static const char *TAG = "xu316";

// XMOS I2C protocol: [resid][cmd][len][data...]
static esp_err_t xu316_write_bytes(uint8_t resid, uint8_t cmd, uint8_t *data, uint8_t len) {
    uint8_t buffer[256];
    buffer[0] = resid;
    buffer[1] = cmd;
    buffer[2] = len;
    memcpy(&buffer[3], data, len);
    
    return i2c_master_write(XU316_I2C_ADDR, buffer, len + 3);
}

static esp_err_t xu316_read_bytes(uint8_t resid, uint8_t cmd, uint8_t *data, uint8_t len) {
    uint8_t write_buf[3] = {resid, cmd | 0x80, len + 1};  // Set read bit
    esp_err_t ret = i2c_master_write(XU316_I2C_ADDR, write_buf, 3);
    if (ret != ESP_OK) return ret;
    
    uint8_t read_buf[256];
    ret = i2c_master_read(XU316_I2C_ADDR, read_buf, len + 1);
    if (ret != ESP_OK) return ret;
    
    memcpy(data, &read_buf[1], len);  // Skip status byte
    return ESP_OK;
}

esp_err_t xu316_init(void) {
    uint8_t version[3];
    esp_err_t ret = xu316_read_bytes(0xF0, 0xD8, version, 3);
    if (ret == ESP_OK) {
        ESP_LOGI(TAG, "XU316 Firmware: v%d.%d.%d", version[0], version[1], version[2]);
    }
    return ret;
}

esp_err_t xu316_set_mute(bool mute) {
    uint8_t value = mute ? 0 : 1;  // 0=mute, 1=unmute
    return xu316_write_bytes(0xF1, 0x10, &value, 1);
}

esp_err_t xu316_get_vnr(uint8_t *vnr_value) {
    return xu316_read_bytes(0xF1, 0x80, vnr_value, 1);
}
```

### 4.3 LED Controller Example

```c
// main/led_controller.c

#include "led_controller.h"
#include "led_strip.h"
#include "esp_log.h"

static const char *TAG = "led";
static led_strip_handle_t led_strip = NULL;

esp_err_t led_controller_init(gpio_num_t gpio_pin) {
    led_strip_config_t strip_config = {
        .strip_gpio_num = gpio_pin,
        .max_leds = 1,
        .led_pixel_format = LED_PIXEL_FORMAT_GRB,
        .led_model = LED_MODEL_WS2812,
        .flags.invert_out = false,
    };
    
    led_strip_rmt_config_t rmt_config = {
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .resolution_hz = 10 * 1000 * 1000,
        .flags.with_dma = false,
    };
    
    esp_err_t ret = led_strip_new_rmt_device(&strip_config, &rmt_config, &led_strip);
    if (ret == ESP_OK) {
        led_set_color(LED_COLOR_GREEN);  // Default: ready
    }
    return ret;
}

esp_err_t led_set_color(uint32_t rgb) {
    uint8_t r = (rgb >> 16) & 0xFF;
    uint8_t g = (rgb >> 8) & 0xFF;
    uint8_t b = rgb & 0xFF;
    
    ESP_ERROR_CHECK(led_strip_set_pixel(led_strip, 0, r, g, b));
    return led_strip_refresh(led_strip);
}

esp_err_t led_set_brightness(uint8_t brightness) {
    return led_strip_set_brightness(led_strip, brightness);
}
```

---

## 5. Testing Strategy

### 5.1 Unit Tests

1. **I2C Communication**
   - Test AIC3204 register read/write
   - Test XU316 register read/write
   - Verify both devices respond correctly

2. **I2S Data Flow**
   - Generate test tone
   - Verify audio output
   - Check for distortion

3. **Button Handler**
   - Test short press
   - Test long press
   - Verify debouncing

4. **LED Control**
   - Test all colors
   - Test brightness levels
   - Test rapid changes

### 5.2 Integration Tests

1. **Playback Flow**
   - Button → LED blue → Play audio → LED green
   - Test multiple consecutive playbacks
   - Test interrupt handling

2. **Recording Flow**
   - Long press → LED red → Record → LED yellow → Transmit → LED green
   - Test different durations
   - Test buffer management

3. **Network Flow**
   - Record → Encode → Transmit → Verify server receipt
   - Test network errors
   - Test retry logic

### 5.3 Performance Tests

1. **Latency**
   - Button press to audio start: < 500ms
   - Recording start latency: < 100ms
   - Network transmission time: measure

2. **Resource Usage**
   - Memory usage over time
   - CPU utilization
   - Task stack usage

3. **Stress Tests**
   - 24+ hour continuous operation
   - Rapid button presses
   - Network disconnection/reconnection

---

## 6. Troubleshooting Guide

### Common Issues and Solutions

**No Audio Output:**
- Verify I2S slave mode configuration
- Check XU316 is providing clocks
- Verify AIC3204 initialization
- Check volume level (not muted)

**Distorted Audio:**
- Check sample rate match (16kHz)
- Verify bit depth (32-bit)
- Check for buffer underruns
- Adjust volume levels

**Button Not Responding:**
- Map D3 to actual GPIO number
- Check pull-up configuration
- Verify debounce timing
- Test ISR installation

**LED Not Working:**
- Check GPIO1 configuration
- Verify WS2812 timing
- Check power supply
- Test with simple pattern

**Recording Fails:**
- Verify XU316 is outputting audio
- Check I2S RX configuration
- Verify PSRAM availability
- Check buffer sizes

**TCP Transmission Fails:**
- Verify network connectivity
- Check server availability
- Verify protocol implementation
- Check firewall settings

---

## 7. Project Timeline

| Week | Phase | Deliverables |
|------|-------|--------------|
| 1 | Infrastructure | SPIFFS, I2C, Button, LED working |
| 2 | Playback | WAV playback through speaker |
| 3 | Recording | Audio recording from XU316 |
| 4 | Network | TCP transmission working |
| 5 | Integration | Complete system with state machine |

---

## 8. Success Criteria

### Minimum Viable Product (MVP):
- ✅ WAV file stored in SPIFFS
- ✅ Button press plays WAV through speaker
- ✅ Volume control via I2C
- ✅ LED indicates system status
- ✅ Record audio from XU316
- ✅ Send recorded audio via TCP

### Quality Metrics:
- Audio playback latency < 500ms
- Recording quality: clear voice at 16kHz
- TCP transmission success rate > 95%
- System uptime > 24 hours
- Memory leaks: 0 bytes/hour
- Button response < 100ms

---

## 9. File Structure

```
esp-smart-speaker/
├── CMakeLists.txt
├── partitions.csv
├── sdkconfig.defaults
├── README.md
├── main/
│   ├── CMakeLists.txt
│   ├── Kconfig.projbuild
│   ├── tcp_client_main.c
│   ├── tcp_client_v4.c
│   ├── board_config.h
│   ├── filesystem_manager.c/h
│   ├── i2c_manager.c/h
│   ├── aic3204_driver.c/h
│   ├── xu316_driver.c/h
│   ├── button_handler.c/h
│   ├── led_controller.c/h
│   ├── audio_playback.c/h
│   ├── audio_recording.c/h
│   ├── wav_decoder.c/h
│   ├── wav_encoder.c/h
│   ├── i2s_output.c/h
│   ├── i2s_input.c/h
│   ├── audio_tcp_client.c/h
│   ├── network_manager.c/h
│   ├── state_machine.c/h
│   ├── app_config.h
│   └── audio_files/
│       └── notification.wav
├── examples/  (reference)
│   ├── arduino_examples/
│   └── esphome_example/
├── plans/
│   └── smart-speaker-plan-complete.md  (this file)
└── managed_components/
    ├── espressif__esp_audio_codec/
    └── espressif__esp_codec_dev/
```

---

## 10. Next Steps

1. **Immediate Actions:**
   - Map D3 to actual GPIO number
   - Create partition table
   - Set up build environment
   - Prepare test WAV file

2. **Phase 1 Start:**
   - Implement filesystem manager
   - Test SPIFFS operations
   - Implement I2C manager
   - Test communication with AIC3204 and XU316

3. **Questions to Resolve:**
   - What is the exact GPIO number for D3?
   - What is the preferred recording duration?
   - What is the server protocol specification?
   - Are there any specific audio quality requirements?

---

## Appendix: References

- [ESP-IDF I2S Driver](https://docs.espressif.com/projects/esp-idf/en/latest/esp32s3/api-reference/peripherals/i2s.html)
- [ESP-IDF I2C Driver](https://docs.espressif.com/projects/esp-idf/en/latest/esp32s3/api-reference/peripherals/i2c.html)
- [LED Strip Component](https://components.espressif.com/components/espressif/led_strip)
- [SPIFFS Documentation](https://docs.espressif.com/projects/esp-idf/en/latest/esp32s3/api-reference/storage/spiffs.html)
- [TLV320AIC3204 Datasheet](https://www.ti.com/product/TLV320AIC3204)
- [XMOS XU316 Documentation](https://www.xmos.com/)
- Arduino Examples in `examples/` folder

---

**Document Version**: 1.0  
**Last Updated**: 2026-01-02  
**Status**: Complete and Ready for Implementation
