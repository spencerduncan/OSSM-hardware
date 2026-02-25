# CLAUDE.md - OSSM Firmware

## Overview

OSSM (Open Source Sex Machine) is an ESP32-based stepper motor device firmware. It drives a linear actuator with pattern-based motion control, BLE remote control, an OLED display, and rotary encoder UI. Built with PlatformIO, Arduino framework, and Boost.SML state machine. Communicates with the RAD Dashboard via BLE, WiFi, and MQTT.

## Tech Stack

- **MCU:** ESP32 (esp32dev, platform espressif32@6.3.2)
- **Framework:** Arduino + ESP-IDF + FreeRTOS
- **C++ Standard:** C++17 (gnu++17)
- **State Machine:** Boost.SML (header-only, `include/boost/sml.hpp`)
- **Motor:** FastAccelStepper (stepper motor with trapezoidal acceleration)
- **Display:** U8g2 (128x64 SSD1306 OLED)
- **BLE:** NimBLE-Arduino 2.1.2
- **LED:** FastLED (WS2812B status indicator)
- **Build:** PlatformIO with 5 environments (development, developmentAJ, staging, production, test)

## Quick Commands

```bash
pio run -e development            # Build development
pio run -e development -t upload  # Build + upload
pio run -e development -t monitor # Serial monitor (115200 baud)
pio test -e test                  # Run unit tests (native platform)
pio check --skip-packages --fail-on-defect high -e production -f src  # Static analysis
```

## Architecture

The codebase uses a **modular architecture** with global state singletons and stateless feature modules. The OSSM class is a deprecated backward-compatibility shim; new code should use the modular patterns described below.

### Project Structure

```
Software/
├── platformio.ini               # Build config (5 environments)
├── pre_build_script.py          # Build-time version injection
├── scripts/                     # CI automation scripts
│   ├── get_next_version.sh      # Semver bump from commit message
│   └── version_bump.sh          # Updates version files
├── src/
│   ├── main.cpp                 # Entry point, FreeRTOS task creation
│   ├── ossm/
│   │   ├── OSSM.h/cpp           # DEPRECATED shim (BLE compat only)
│   │   ├── Events.h             # State machine event structs
│   │   ├── state/               # ** Core state machine **
│   │   │   ├── machine.h        # Boost.SML transition table
│   │   │   ├── state.h/cpp      # State machine instance + init
│   │   │   ├── actions.h/cpp    # State machine action functions
│   │   │   ├── guards.h/cpp     # State machine guard predicates
│   │   │   ├── settings.h/cpp   # Global settings singleton
│   │   │   ├── session.h/cpp    # Session data (time, strokes, distance)
│   │   │   ├── calibration.h/cpp# Homing calibration state
│   │   │   ├── motion.h/cpp     # Motion target state
│   │   │   ├── menu.h/cpp       # Menu navigation state
│   │   │   ├── ble.h/cpp        # BLE connection state
│   │   │   └── error.h/cpp      # Error state
│   │   ├── homing/              # Home switch calibration logic
│   │   ├── menu/                # Menu navigation logic
│   │   ├── simple_penetration/  # Linear back-and-forth mode
│   │   ├── stroke_engine/       # Pattern-based motion control
│   │   ├── play_controls/       # STROKE->DEPTH->SENSATION cycling
│   │   ├── pattern_controls/    # Pattern selection UI
│   │   └── pages/               # UI screens
│   │       ├── hello.h/cpp      # Startup animation
│   │       ├── preflight.h/cpp  # Safety checks (knob at zero)
│   │       ├── pairing.h/cpp    # QR code pairing flow
│   │       ├── update.h/cpp     # OTA firmware updates
│   │       ├── wifi.h/cpp       # WiFi portal
│   │       ├── help.h/cpp       # Help screen
│   │       └── error.h/cpp      # Error display
│   ├── services/                # Hardware abstraction layer
│   │   ├── board.h/cpp          # Board init (GPIO, stepper, encoder, LED)
│   │   ├── stepper.h/cpp        # FastAccelStepper motor init
│   │   ├── display.h/cpp        # OLED display (mutex-protected)
│   │   ├── encoder.h/cpp        # Rotary encoder (interrupt-driven)
│   │   ├── led.h/cpp            # FastLED status indicators
│   │   ├── wm.h/cpp             # WiFiManager
│   │   ├── tasks.h/cpp          # FreeRTOS task utilities
│   │   └── communication/
│   │       ├── nimble.h/cpp     # BLE server implementation
│   │       ├── mqtt.h/cpp       # MQTT client
│   │       ├── queue.h/cpp      # Streaming position queue
│   │       ├── command.hpp      # BLE command parsing
│   │       ├── state.hpp        # Device state telemetry
│   │       ├── config.hpp       # Configuration via BLE
│   │       ├── patterns.hpp     # Pattern list BLE service
│   │       ├── gpio.hpp         # GPIO status BLE service
│   │       └── wifi.hpp         # WiFi utilities
│   ├── constants/
│   │   ├── Pins.h               # All GPIO pin definitions
│   │   ├── Config.h             # System parameters
│   │   ├── Menu.h               # Menu options enum
│   │   ├── UserConfig.h         # Language, metric, knob config
│   │   ├── Version.h            # Firmware version (auto-updated by CI)
│   │   ├── LogTags.h            # ESP_LOG tag constants
│   │   ├── Images.h             # OLED bitmap data
│   │   └── copy/                # Localized UI strings
│   │       ├── en-us.h          # English
│   │       └── fr.h             # French
│   ├── structs/
│   │   ├── SettingPercents.h    # Global settings struct
│   │   ├── Points.h             # Coordinate structs
│   │   └── LanguageStruct.h     # Localization data
│   ├── utils/
│   │   ├── RecursiveMutex.h     # Thread-safe state machine mutex
│   │   ├── StateLogger.h        # Boost.SML debug logger
│   │   ├── StrokeEngineHelper.h # Sensation calc, deadzone detection
│   │   ├── analog.h             # Potentiometer smoothing
│   │   ├── ble.h                # BLE utilities
│   │   ├── format.h             # String formatting
│   │   ├── getEfuseMac.h        # MAC address retrieval
│   │   ├── random.h             # Random number generation
│   │   └── update.h             # OTA update utilities
│   ├── components/
│   │   └── HeaderBar.h/cpp      # Status bar display component
│   ├── command/
│   │   └── commands.hpp         # BLE command enum
│   └── extensions/
│       └── u8g2Extensions.h     # U8g2 OLED extensions
├── lib/
│   └── StrokeEngine/            # Custom motion control library
│       └── src/
│           ├── StrokeEngine.h/cpp # Motion engine API
│           ├── pattern.h        # Pattern base class
│           └── PatternMath.h    # Pattern math utilities
├── include/
│   └── boost/sml.hpp            # Boost.SML header-only library
└── test/                        # Unit tests (Unity + ArduinoFake)
    ├── test_measurements/       # Measurement conversion tests
    └── test_strings/            # String formatting tests
```

## Global State Singletons

The architecture uses global singletons instead of the old monolithic OSSM class. Import the relevant header to access state:

| Singleton      | Header                        | Purpose                                    |
|----------------|-------------------------------|--------------------------------------------|
| `settings`     | `ossm/state/settings.h`      | User-adjustable params (speed, stroke, etc)|
| `session`      | `ossm/state/session.h`       | Session data (time, stroke count, distance)|
| `calibration`  | `ossm/state/calibration.h`   | Homing calibration results                 |
| `bleState`     | `ossm/state/ble.h`           | BLE connection status                      |
| `menuState`    | `ossm/state/menu.h`          | Current menu selection                     |
| `motion`       | `ossm/state/motion.h`        | Motion targets (position, velocity, time)  |
| `errorState`   | `ossm/state/error.h`         | Error message state                        |
| `stateMachine` | `ossm/state/state.h`         | Boost.SML state machine instance (pointer) |

**Pattern:** Access state directly via globals. Do NOT add new members to the OSSM class.

## Hardware Pin Map

| Function          | Pin(s)  | Namespace            | Notes                          |
|-------------------|---------|----------------------|--------------------------------|
| STEP signal       | 14      | Pins::Driver         | Stepper pulse output           |
| DIR signal        | 27      | Pins::Driver         | Stepper direction              |
| Motor Enable      | 26      | Pins::Driver         | Stepper enable (active low)    |
| Limit Switch      | 12      | Pins::Driver         | Homing/calibration endstop     |
| E-Stop            | 19      | Pins::Driver         | Emergency stop                 |
| Current Sensor    | 36      | Pins::Driver         | Analog current monitoring      |
| Display SDA       | 21      | Pins::Remote         | I2C data                       |
| Display SCL       | 19      | Pins::Remote         | I2C clock (shared with E-stop) |
| RGB LED           | 25      | Pins::Display        | WS2812B status LED             |
| Speed Pot (ADC)   | 34      | Pins::Remote         | Analog speed knob              |
| Encoder Switch    | 35      | Pins::Remote         | Rotary encoder button          |
| Encoder A         | 18      | Pins::Remote         | Rotary encoder phase A         |
| Encoder B         | 5       | Pins::Remote         | Rotary encoder phase B         |
| WiFi Reset        | 23      | Pins::Wifi           | WiFi config reset button       |
| Expansion         | 2, 15, 22, 33 | Pins::GPIO    | Unused GPIO                    |

## State Machine (Boost.SML)

The state machine definition lives in `src/ossm/state/machine.h`. States flow through:

```
idle -> homing -> menu -> operation modes -> (back to menu or error)
```

### State Flow

```
idle --> homing.forward --> homing.backward --> menu.idle
                                            \-> error (stroke too short)

menu.idle --> simplePenetration[.preflight] --> simplePenetration.idle
          --> strokeEngine[.preflight] --> strokeEngine.idle <-> strokeEngine.pattern
          --> streaming[.preflight] --> streaming.idle
          --> pairing[.wifi] --> pairing.idle
          --> update.checking --> update.updating / update.idle
          --> wifi.idle
          --> help.idle
          --> restart

Any operation mode + longPress --> menu (with emergencyStop + setNotHomed)
error.idle + buttonPress --> error.help + buttonPress --> restart
```

### Events (defined in `ossm/Events.h`)

| Event          | Trigger                              |
|----------------|--------------------------------------|
| `ButtonPress`  | Encoder button single click          |
| `DoublePress`  | Encoder button double click          |
| `LongPress`    | Encoder button long press            |
| `Done`         | Operation/task completed             |
| `Error`        | Error condition detected             |
| `BleClick`     | BLE command received                 |

### Guards (defined in `ossm/state/guards.h`)

Key guards: `isPreflightSafe`, `isNotHomed`, `isFirstHomed`, `isStrokeTooShort`, `isOption(Menu::X)`, `isOnline`, `isUpdateAvailable`

### Actions (defined in `ossm/state/actions.h`)

Key actions: `drawHello`, `startHoming`, `drawMenu`, `drawPreflight`, `drawPlayControls`, `startSimplePenetration`, `startStrokeEngine`, `startStreaming`, `emergencyStop`, `setHomed`, `setNotHomed`, `drawHelp`, `drawError`, `drawWiFi`, `drawUpdate`, `restart`, etc.

### Thread Safety

- State machine: `sml::thread_safe<ESP32RecursiveMutex>`
- Display: Mutex-protected (see `services/display.h`)
- Logging: `StateLogger` traces all events, guards, actions, and state changes

## FreeRTOS Tasks

| Task           | Priority | Pin | Purpose                                   |
|----------------|----------|-----|-------------------------------------------|
| Button polling | Max-1    | 0   | 25ms interval input processing            |
| NimBLE init    | Max-1    | 0   | Deferred BLE/WiFi/MQTT start (waits for menu.idle) |
| Header bar     | Normal   | -   | Status bar display updates                |
| Motor control  | Normal   | -   | Separate task per operation mode           |

## Motor Control

Three operation modes:

**StrokeEngine Mode** - 7 built-in patterns:
- SimpleStroke, TeasingPounding, RoboStroke, HalfnHalf, Deeper, StopNGo, Insist
- Speed: BLE 0-100% x 3 = strokes per minute
- Stroke/Depth: percentage -> converted to mm via calibrated stroke length
- Sensation: pattern-specific modifier (-100 to 100)

**SimplePenetration Mode** - Pure linear oscillation, no pattern logic

**Streaming Mode** - Real-time position from BLE (`stream:POS:TIME`)

### StrokeEngine Library (`lib/StrokeEngine/`)

Custom motion control library with its own state machine:

```
UNDEFINED -> READY -> PATTERN / SETUPDEPTH / STREAMING
```

- Trapezoidal acceleration profiles
- Machine geometry: `physicalTravel` (mm) + `keepoutBoundary` (mm)
- Motor properties: `maxSpeed`, `maxAcceleration`, `stepsPerMillimeter`

## BLE Protocol

- **Service UUID:** `522b443a-4f53-534d-0001-420badbabe69`
- **Characteristics:**
  - Command (0x1000) - Write
  - State (0x2000) - Read/Notify
  - Patterns (0x3000) - Read
  - GPIO (0x4000) - Read
  - Config (0x5000) - Read/Write
  - WiFi (0x6000) - Read
- **Command Format:** `go:{mode}`, `set:{param}:{value}`, `stream:{pos}:{time}`
- **Safety:** Speed ramps down over 2s on BLE disconnect

## Settings (SettingPercents)

```cpp
struct SettingPercents {
    float speed;       // 0-100%
    float stroke;      // 0-100%
    float sensation;   // 0-100%
    float depth;       // 0-100%
    StrokePatterns pattern;
    float speedKnob;   // Physical pot reading
    std::optional<float> speedBLE; // BLE override
};
```

Access via `settings` global (from `ossm/state/settings.h`), not `OSSM::setting`.

## Safety Features

- **Preflight check:** Speed knob must be at zero before operation starts
- **Emergency stop:** Long button press kills motor immediately and returns to menu
- **BLE disconnect:** Speed ramps down over 2s (not instant stop)
- **Keepout boundaries:** Soft endstops prevent travel beyond safe range
- **Home switch:** Calibration required before any operation mode can start
- **Not-homed on e-stop:** Emergency stop invalidates homing, requiring recalibration

## Build Configuration

### Environments

| Env           | Debug | Framework         | Notable Flags                                |
|---------------|-------|-------------------|----------------------------------------------|
| development   | 4     | arduino + espidf  | `DEBUG_TALKATIVE`, localhost servers          |
| developmentAJ | 4     | arduino + espidf  | Custom hardware, hardcoded WiFi              |
| staging       | 4     | arduino + espidf  | Production servers, debug logging            |
| production    | 2     | arduino + espidf  | Production servers, minimal logging          |
| test          | 0     | native            | `UNITY_INCLUDE_DOUBLE`, ArduinoFake          |

### Build Script

`pre_build_script.py` runs before compilation:
- Sets `SW_VERSION` from environment or GITHUB_ENV

### Version Management

- `src/constants/Version.h` - compiled into firmware (auto-updated by CI)
- `version.json` (root) - canonical version file
- `scripts/get_next_version.sh` - determines semver bump from commit message
- `scripts/version_bump.sh` - updates both version files

### Flash Partitions

Uses `min_spiffs.csv` (PlatformIO built-in minimal SPIFFS partition).

## Code Style

- **Formatter:** clang-format (Google-based, see `.clang-format`)
- **Column limit:** 80
- **Indent:** 4 spaces, no tabs
- **Line endings:** LF (Unix-style)
- **Brace style:** Attach (K&R)
- **Pointer alignment:** Left (`int* ptr`)

## Libraries

| Library                        | Version  | Purpose                    |
|--------------------------------|----------|----------------------------|
| NimBLE-Arduino                 | ^2.1.2   | BLE stack                  |
| FastAccelStepper               | ^0.30.13 | Stepper motor control      |
| U8g2                           | ^2.35.8  | OLED display (SSD1306)     |
| FastLED                        | ^3.6.0   | RGB LED status             |
| ArduinoJson                    | latest   | JSON parsing               |
| QRCode                         | ^0.0.1   | QR code generation         |
| Ai Esp32 Rotary Encoder        | ^1.6     | Rotary encoder             |
| OneButton                      | ^2.5.0   | Button debouncing          |
| WiFiManager (git)              | latest   | WiFi config portal         |
| ArduinoFake                    | ^0.4.0   | Test mocking (test only)   |

## Testing

- Framework: Unity (PlatformIO native)
- Mocking: ArduinoFake
- Test directories: `test/test_measurements/`, `test/test_strings/`
- Run: `pio test -e test`
- CI runs tests on every PR that touches `Software/`

## Important Rules

- Never commit credentials or WiFi passwords
- State machine (`state/machine.h`) is the single source of truth for device behavior
- Use global state singletons, not the deprecated OSSM class for new code
- Display access must use mutex protection
- Homing calibration must complete before any operation mode can start
- Speed knob preflight check is a safety requirement - don't bypass it
- BLE disconnect must always trigger gradual ramp-down, never instant stop
- StrokeEngine keepout boundaries are safety-critical - respect them
- Emergency stop must invalidate homing (setNotHomed)
- All operation modes must check `isNotHomed` guard before starting

## Workflow

- Be opinionated but explain reasoning.
- If you learn something new about this project, add it to this file.
- Always verify state machine transitions when modifying device behavior.
- Run `pio test -e test` to validate firmware changes.
- Run `pio check --skip-packages --fail-on-defect high -e production -f src` for static analysis.
