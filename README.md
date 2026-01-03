# ESP32-S3 Smart Speaker Project

**Board**: XIAO ReSpeaker Lite (ESP32-S3 + XU316 + AIC3204)
**Version**: 1.0.0
**Status**: Phase 2 Complete - Audio Playback

## Project Overview

This project implements a smart speaker application on the XIAO ReSpeaker Lite board, featuring:
- Audio playback from SPIFFS storage
- Audio recording from XU316-processed microphones
- Network transmission of recorded audio via TCP
- Visual feedback via RGB LED
- User interaction via button control

## Hardware Components

- **ESP32-S3**: Main MCU (8MB Flash, 8MB PSRAM)
- **XMOS XU316**: Audio DSP (I2C: 0x42) - microphone processing
- **TLV320AIC3204**: Audio codec (I2C: 0x18) - speaker output
- **WS2812 RGB LED**: GPIO1 - status indication
- **User Button**: GPIO3 (D3) - user interaction

## Board Architecture and Connections

### 1. XIAO ESP32 S3 Connections
The main microcontroller (XIAO ESP32 S3) manages communication and I/O:
- **Left Side (Pins 1–7):**
  - Pin 1 (XIAO_WS2812): RGB LED control signal.
  - Pin 2 (XU316_RST): XU316 Reset signal.
  - Pin 3 (XIAO_D2): Connected to USR button (via BUT_A).
  - Pin 4 (XIAO_D3): Digital I/O.
  - Pin 5 (I2C_SDA): I2C Data (4.7kΩ pull-up to 3.3V).
  - Pin 6 (I2C_SCL): I2C Clock (4.7kΩ pull-up to 3.3V).
  - Pin 7 (DIN): Connected to I2S_DIN_SEC (via R36).
- **Right Side (Pins 8–14):**
  - Pin 8 (DOUT): Connected to I2S_DIN_XIAO.
  - Pin 9 (I2S_LRCK): I2S Word Select.
  - Pin 10 (I2S_BCLK): I2S Bit Clock.
  - Pin 11 (I2S_MCLK): I2S Master Clock.
  - Pin 12 (3V3): +3.3V power rail.
  - Pin 13 (GND): Ground.
  - Pin 14 (5V): +5V power rail.

### 2. System Architecture

#### Power Management
- **USB Powered:**
  - **Main 5V Rail:** Powers the MCU and Audio Amplifier (NS4830) via a diode. Feeds the 5V -> 3.3V DC/DC Converter.
  - **3.3V Rail:** Powers the DSP (XU316), DAC (AIC3204), and downstream regulators.
  - **1.8V Rail:** Derived from 3.3V; powers DSP and DAC.
  - **0.9V Rail:** Derived from 3.3V; powers DSP core.

#### Audio Processing & Output
- **DSP (XU316):** Central audio processing unit. Receives USB data, handles routing to/from DAC and Mic. Clocked by an external 24MHz crystal.
- **DAC (TLV320AIC3204):** Stereo codec. Receives I2S from DSP, converts to analog.
- **Amplifier (NS4830):** Amplifies analog signal from DAC for the Speaker Header.

#### Audio Input & Hardware Mute
- **Microphone (MSM261D3526H1CPM):** Captured audio is routed through a hardware mute circuit.
- **Hardware Mute Logic:**
  - A physical button toggles a **D Flip-Flop (SN74AUP1G74)**.
  - The flip-flop state controls switches that interrupt the signal path between the Mic, the **Buffer (SN74LVC125)**, and the DSP, ensuring a true hardware-level disconnect.

### 3. Expansion Connector
- Pin 1: +3.3V
- Pin 2: GND
- Pin 3: BUT_A (USR Button signal)
- Pin 4: XIAO_D2
- Pin 5: XIAO_D3
- Pin 6: GND
*Note: Pin 3 (BUT_A) and Pin 4 (XIAO_D2) are connected to route the USR button signal to ESP32-S3 pin D2.*

## Current Implementation Status

### ✅ Phase 1: Basic Infrastructure (COMPLETE)

**Implemented Components:**
- [`board_config.h`](main/board_config.h) - Hardware configuration and GPIO definitions
- [`filesystem_manager.c/h`](main/filesystem_manager.c) - SPIFFS filesystem operations
- [`i2c_manager.c/h`](main/i2c_manager.c) - I2C bus management for AIC3204 and XU316
- [`aic3204_driver.c/h`](main/aic3204_driver.c) - TLV320AIC3204 codec control
- [`xu316_driver.c/h`](main/xu316_driver.c) - XMOS XU316 processor control
- [`button_handler.c/h`](main/button_handler.c) - Button with debouncing and long press detection
- [`led_controller.c/h`](main/led_controller.c) - WS2812 LED control with effects
- [`app_config.h`](main/app_config.h) - Application configuration constants
- [`partitions.csv`](partitions.csv) - Custom partition table with SPIFFS
- [`sdkconfig.defaults`](sdkconfig.defaults) - ESP-IDF configuration defaults
- [`Kconfig.projbuild`](main/Kconfig.projbuild) - Project-specific configuration options

**Features:**
- ✅ SPIFFS filesystem mounted and operational
- ✅ I2C communication with AIC3204 codec
- ✅ I2C communication with XU316 processor
- ✅ Button press detection (short and long press)
- ✅ LED color control and effects (blink, pulse)
- ✅ Volume control via AIC3204
- ✅ XU316 firmware version reading
- ✅ VNR (Voice Noise Reduction) value reading

### ✅ Phase 2: Audio Playback (COMPLETE)

**Implemented Components:**
- [`audio_playback.c/h`](main/audio_playback.c) - Playback management
- [`wav_decoder.c/h`](main/wav_decoder.c) - WAV file parsing
- [`i2s_output.c/h`](main/i2s_output.c) - I2S TX operations

**Features:**
- ✅ WAV file playback from SPIFFS
- ✅ I2S TX in slave mode (XU316 provides clocks)
- ✅ Support for 16-bit and 32-bit PCM audio
- ✅ Automatic bit depth conversion
- ✅ Synchronous and asynchronous playback
- ✅ Volume control integration
- ✅ Playback statistics tracking
- ✅ Button-triggered playback
- ✅ LED status indication

### 🚧 Phase 3: Audio Recording (PLANNED)

**To Be Implemented:**
- `audio_recording.c/h` - Recording management
- `wav_encoder.c/h` - WAV file creation
- `i2s_input.c/h` - I2S RX operations

### 🚧 Phase 4: Network Transmission (PLANNED)

**To Be Implemented:**
- `audio_tcp_client.c/h` - TCP audio transmission
- `network_manager.c/h` - Network state management

### 🚧 Phase 5: Integration (PLANNED)

**To Be Implemented:**
- `state_machine.c/h` - Application state management

## Building and Flashing

### Prerequisites

- ESP-IDF v5.x installed and configured
- XIAO ReSpeaker Lite board connected via USB

### Build Commands

```bash
# Set ESP-IDF environment
. $HOME/esp/esp-idf/export.sh

# Configure project (optional)
idf.py menuconfig

# Build project
idf.py build

# Flash to device
idf.py -p /dev/ttyACM0 flash

# Monitor output
idf.py -p /dev/ttyACM0 monitor
```

### Windows Commands

```cmd
# Build project
idf.py build

# Flash to device (adjust COM port as needed)
idf.py -p COM3 flash monitor
```

## Phase 2 Testing

The current Phase 2 implementation provides audio playback functionality:

### Test Instructions

1. **Power on the board** - LED will show RGB startup sequence (Red → Green → Blue)
2. **LED turns green** - System is ready
3. **Short press button** - Plays WAV file from SPIFFS (LED turns blue during playback)
4. **Press again during playback** - Stops playback
5. **Long press button** (hold for 1 second) - Cycles through volume levels (MAX → HIGH → MEDIUM → LOW)

### Expected Serial Output

```
I (xxx) smart_speaker: === XIAO ReSpeaker Lite Smart Speaker ===
I (xxx) smart_speaker: Version: 1.0.0
I (xxx) smart_speaker: Phase 1: Basic Infrastructure Test
I (xxx) smart_speaker: Initializing SPIFFS...
I (xxx) smart_speaker: SPIFFS: 1536 KB total, 0 KB used
I (xxx) smart_speaker: Initializing I2C bus...
I (xxx) smart_speaker: Scanning I2C bus...
I (xxx) i2c: Found device at address: 0x18 (AIC3204)
I (xxx) i2c: Found device at address: 0x42 (XU316)
I (xxx) smart_speaker: AIC3204 initialized successfully
I (xxx) smart_speaker: Volume set to 0x10
I (xxx) xu316: XU316 Firmware: v1.2.3
I (xxx) smart_speaker: XU316 VNR value: 50
I (xxx) smart_speaker: LED controller initialized successfully
I (xxx) smart_speaker: Button handler initialized successfully
I (xxx) smart_speaker: Phase 1 Infrastructure Test Complete!
```

## Configuration

### Audio Configuration

Edit [`main/Kconfig.projbuild`](main/Kconfig.projbuild) or use `idf.py menuconfig`:

- **Audio Sample Rate**: 16000 Hz (default)
- **Recording Duration**: 10 seconds (default)
- **Default Volume**: 0x10 (default)
- **TCP Server IP**: 192.168.1.100 (default)
- **TCP Server Port**: 3333 (default)

### Hardware Configuration

Edit [`main/board_config.h`](main/board_config.h):

- GPIO pin assignments
- I2C addresses
- Audio parameters
- LED colors
- Buffer sizes

## Pin Mapping

| Function | GPIO | Description |
|----------|------|-------------|
| I2S BCK | GPIO8 | Bit Clock (from XU316) |
| I2S WS | GPIO7 | Word Select (from XU316) |
| I2S DOUT | GPIO43 | Data Out to AIC3204 |
| I2S DIN | GPIO44 | Data In from XU316 |
| I2C SDA | GPIO5 | I2C Data |
| I2C SCL | GPIO6 | I2C Clock |
| RGB LED | GPIO1 | WS2812 LED |
| Button | GPIO3 | User Button (D3) |

## I2C Devices

| Device | Address | Description |
|--------|---------|-------------|
| AIC3204 | 0x18 | TLV320AIC3204 Audio Codec |
| XU316 | 0x42 | XMOS Audio Processor |

## Audio Output and Jack Detection

By default, the ReSpeaker Lite outputs audio via the speaker connected to the JST 2-pin connector (JST speaker). When an external headphone or speaker is plugged into the 3.5mm Jack, the audio output can be switched to the external device.

### Hardware Implementation
- **AUDIO_PA_EN**: This pin is set to HIGH by the XMOS XU316 by default, enabling the onboard power amplifier. Users can control this pin via the I2C interface (RESID 241, CMD 0x10).
- **MICDET**: The 3.5mm jack includes a MICDET pin that is connected to GND when the jack is empty and is floating when a plug is fully engaged.
- **Note**: The MICDET pin is **NOT** connected to the ESP32-S3. Automatic switching must be handled by the application logic or user interaction if detection is implemented via other means (e.g., through the codec).

### Software Control (AIC3204)
The audio output path is controlled by configuring the TLV320AIC3204 codec:
- **JST Speaker (LOL/LOR)**: Write `0x40` to Page 1, Registers `0x12` (LOL) and `0x13` (LOR) to disable/mute.
- **3.5mm Jack (HPL/HPR)**: Write `0x40` to Page 1, Registers `0x10` (HPL) and `0x11` (HPR) to disable/mute.
- To enable an output, write `0x00` (0dB gain) or the desired gain value to these registers.

## LED Status Indicators

| Color | Status |
|-------|--------|
| Green | Idle / Ready |
| Blue | Playing Audio |
| Yellow | Volume Adjustment |
| Red | Error |

## Troubleshooting

### No LED Response
- Check GPIO1 connection
- Verify WS2812 power supply
- Check LED strip component installation

### Button Not Working
- Verify GPIO3 (D3) connection
- Check pull-up resistor configuration
- Test with multimeter for button continuity

### I2C Communication Fails
- Run I2C bus scan to detect devices
- Check SDA (GPIO5) and SCL (GPIO6) connections
- Verify I2C pull-up resistors (typically 4.7kΩ)
- Check device addresses (0x18 for AIC3204, 0x42 for XU316)

### Build Errors
- Ensure ESP-IDF v5.x is properly installed
- Run `idf.py fullclean` and rebuild
- Check that all dependencies are installed
- Verify `led_strip` component is available

## Project Structure

```
esp-smart-speaker/
├── CMakeLists.txt              # Top-level CMake configuration
├── partitions.csv              # Custom partition table
├── sdkconfig.defaults          # Default SDK configuration
├── README.md                   # This file
├── PHASE1_COMPLETE.md          # Phase 1 completion report
├── PHASE2_COMPLETE.md          # Phase 2 completion report
├── main/
│   ├── CMakeLists.txt          # Main component CMake
│   ├── Kconfig.projbuild       # Project configuration menu
│   ├── idf_component.yml       # Component dependencies
│   ├── tcp_client_main.c       # Main application
│   ├── board_config.h          # Hardware definitions
│   ├── app_config.h            # Application configuration
│   ├── filesystem_manager.c/h  # SPIFFS operations
│   ├── i2c_manager.c/h         # I2C bus management
│   ├── aic3204_driver.c/h      # AIC3204 codec driver
│   ├── xu316_driver.c/h        # XU316 processor driver
│   ├── button_handler.c/h      # Button handler
│   ├── led_controller.c/h      # LED controller
│   ├── wav_decoder.c/h         # WAV file parser
│   ├── i2s_output.c/h          # I2S TX operations
│   └── audio_playback.c/h      # Audio playback manager
├── plans/
│   └── smart-speaker-plan-complete.md  # Complete implementation plan
└── managed_components/
    ├── espressif__esp_audio_codec/
    └── espressif__led_strip/
```

## References

- [ESP-IDF Programming Guide](https://docs.espressif.com/projects/esp-idf/en/latest/esp32s3/)
- [TLV320AIC3204 Datasheet](https://www.ti.com/product/TLV320AIC3204)
- [XMOS XU316 Documentation](https://www.xmos.com/)
- [Complete Implementation Plan](plans/smart-speaker-plan-complete.md)

## License

This project is provided as-is for educational and development purposes.

## Contributing

This is an active development project. Contributions and suggestions are welcome!

---

**Last Updated**: 2026-01-02
**Phase**: 2 of 5 Complete
