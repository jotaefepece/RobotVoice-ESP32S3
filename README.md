# RobotVoice

RobotVoice is a standalone voice recorder for the ESP32-S3, implemented in C and C++ using ESP-IDF. It captures spoken audio, detects silence to end a recording automatically, stores recordings as WAV files in internal flash memory, and plays them through a digital audio amplifier.

The device is operated with three physical controls and does not require an internet connection, a computer, a display, or an external memory card during normal operation.

The project combines digital audio acquisition, signal processing, embedded memory management, persistent file storage, and a component-based software architecture. The audio recording, playback, storage, and input components are separated from the application logic so they can be reused in other embedded projects.

## Functionality

- Voice recording initiated by the user.
- Automatic recording termination based on voice activity and silence.
- Variable recording duration, with a configured maximum of 30 seconds.
- Mono PCM audio at 16 kHz and 16-bit resolution.
- DC offset filtering and digital gain during audio acquisition.
- Persistent storage of up to eight WAV recordings.
- Automatic replacement of the oldest recording when the history is full.
- Circular navigation through recordings, starting with the most recent.
- Audio playback and audible feedback for user actions.
- Recovery of saved recordings after a power cycle.

## Hardware

The reference implementation uses an ESP32-S3 Mini N16R8 development board with 16 MB of flash memory and 8 MB of octal PSRAM. Audio acquisition and playback use separate I2S interfaces.

The prototype consists of:

- ESP32-S3 Mini N16R8 development board.
- INMP441 digital I2S MEMS microphone.
- MAX98357A I2S audio amplifier.
- Loudspeaker compatible with the amplifier.
- Three TTP223 capacitive touch button modules.
- Suitable power supply and interconnections.

The ESP32-S3 operates at 240 MHz, and the PSRAM is configured for octal operation at 80 MHz.

### Pin configuration

The following assignments correspond to the ESP32-S3 Mini prototype tested with ESP-IDF. GPIO assignments may differ on other boards.

INMP441 microphone, connected to I2S0:

- SCK (BCLK): GPIO 13
- WS (LRCLK): GPIO 17
- SD (data): GPIO 7
- L/R: GND for left-channel operation
- VDD: 3.3 V
- GND: common ground

MAX98357A amplifier, connected to I2S1:

- BCLK: GPIO 42
- LRC (WS): GPIO 15
- DIN: GPIO 21
- Supply: according to the amplifier module's specifications
- GND: common ground

TTP223 touch buttons, configured for active-high momentary operation and powered at 3.3 V:

- Record: GPIO 2
- Play: GPIO 5
- Navigate: GPIO 41

Connect the loudspeaker to the amplifier's speaker output terminals, not between an output terminal and ground. Refer to the specifications of the particular amplifier module and development board when selecting the power supply.

GPIO assignments are centralized in the `board_config` component.

## Operation

Touch the record button once. A 440 Hz tone indicates that recording is about to begin. Speak after the tone. The recording ends when the configured silence condition is met or the maximum duration is reached.

The captured audio is stored as a WAV file in LittleFS. A second 440 Hz tone indicates successful completion, and the new recording becomes the selected item.

The play button reproduces the selected recording. The navigation button selects the preceding recording and emits a short 880 Hz tone. After the oldest recording, navigation returns to the most recent one.

When the history contains eight recordings, the next successful recording replaces the oldest one. This maintains a bounded local history without requiring manual file management.

After restarting the device, the recording list is recovered from flash memory and the most recent valid recording is selected automatically.

## Software architecture

The firmware uses native ESP-IDF rather than the Arduino framework. The ESP-IDF I2S driver provides separate acquisition and playback interfaces. The application coordinates the following components:

- `board_config`: centralized GPIO configuration.
- `storage`: NVS initialization and LittleFS mounting.
- `audio_recorder`: microphone acquisition, PCM conversion, signal conditioning, and silence-based recording termination.
- `audio_player`: PCM playback and audible feedback through the I2S amplifier.
- `buttons`: digital input handling and detection of button presses.
- `audio_file`: WAV file creation, validation, persistent storage, history management, and navigation.

The main application initializes these components and coordinates their operation. A complete audio recording is held temporarily in PSRAM before being saved to flash. Playback loads the selected recording into PSRAM and releases the buffer when playback finishes.

The recording and playback components do not depend on the file history or button handling. This separation allows them to be used independently in other embedded audio applications.

## Memory management

The prototype uses a custom partition table for its 16 MiB flash memory. NVS occupies 24 KiB, the PHY initialization partition occupies 4 KiB, the factory application partition occupies 8,128 KiB, and LittleFS occupies 8 MiB at offset `0x800000`.

The recording format uses two bytes per sample. At 16,000 samples per second, a 30-second recording requires 960,000 bytes of PCM data. The corresponding WAV file contains an additional 44-byte header.

Eight maximum-duration WAV files therefore require 7,680,352 bytes before filesystem overhead. Actual files are sized according to the number of captured samples rather than being padded to the maximum duration.

Recordings are assigned sequential filenames such as `audio_00000001.wav`. On startup, the application reconstructs the recording history from these filenames and verifies the WAV headers and file lengths. The recording index does not require a separate NVS entry.

The storage component writes new recordings to a temporary file, closes and validates the file, and then publishes it under its final name. When sufficient free space is available, the oldest recording is removed only after the new one has been saved. If the partition is almost full, the oldest recording may need to be removed before writing the replacement.

## Build and installation

The reference project was developed and compiled using ESP-IDF v6.0.2 on Linux.

The ESP-IDF environment must be installed and active. Preserve the project's ESP32-S3 target configuration, custom partition table, PSRAM settings, and LittleFS component dependency.

Open a terminal in the root directory of the project and build the firmware:

```bash
idf.py build
```

Connect the development board to the computer and identify its serial port. For the reference USB connection on Linux, the device was available as `/dev/ttyACM0`.

Flash the firmware and open the serial monitor:

```bash
idf.py -p /dev/ttyACM0 -b 115200 flash monitor
```

Replace the port if the operating system assigns a different one. If necessary, use the board's BOOT and RESET buttons to enter the flashing mode.

The firmware is intended to preserve existing NVS and LittleFS data across normal restarts and firmware updates using the same partition layout. A complete flash erase or filesystem format removes stored data.

## Hardware validation

The recording and playback subsystems were tested on two ESP32-S3 Mini N16R8 boards. The validation process included microphone capture, automatic recording termination, PCM playback, and audible feedback.

In the documented persistent storage test, eleven recordings of different durations were created. The application removed the first three when the history reached its capacity and retained the eight most recent recordings.

The retained recordings represented 54.28 seconds of audio and 1,737,312 bytes of WAV data, excluding filesystem overhead. Their durations ranged from 3.20 to 13.74 seconds.

The same session verified circular navigation in descending recording order and playback of previously saved files. The recordings were also confirmed to remain available after disconnecting and reconnecting the device's power supply.

The following lines are extracted from the serial monitor during that test. The original firmware log messages are retained in Spanish.

```text
AudioFile: Guardado: /littlefs/audio_00000008.wav | 3.20 s | 102444 bytes
AudioFile: Seleccion: 1/8 (audio_00000008.wav)
AudioFile: Eliminado el mas antiguo: /littlefs/audio_00000001.wav
AudioFile: Guardado: /littlefs/audio_00000009.wav | 5.42 s | 173484 bytes
AudioFile: Seleccion: 1/8 (audio_00000009.wav)
```

The documented hardware test demonstrates persistent storage, replacement of the oldest file, circular navigation, and reliable playback of recordings of different lengths.

## Operating constraints

The current implementation performs recording, playback, and file navigation sequentially. Button actions are not accepted while an audio operation is in progress.

Silence detection is based on audio signal levels and can be affected by the acoustic environment. Saving a recording can take several seconds depending on its duration.

The eight-file capacity is designed around the configured maximum recording duration and available flash space. When the history occupies nearly all available storage, an interrupted replacement may leave seven valid recordings instead of eight. The remaining recordings are retained. The recorded hardware validation used different-length recordings; it does not establish the worst-case behavior of eight consecutive 30-second files.

## Author

José Fernando Poblete Cabezas

