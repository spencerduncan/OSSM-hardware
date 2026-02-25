# CLAUDE.md - OSSM (Open Source Sex Machine)

## Project Overview

OSSM ("awesome") is an open-source, servo-powered belt-driven linear actuator sex machine. This monorepo contains firmware, hardware designs, 3D-printable parts, and documentation. Maintained by [Research and Desire](https://researchanddesire.com) with KinkyMakers community support.

**License:** CERN Open Hardware Licence Version 2 - Strongly Reciprocal

**Current Version:** See `version.json` (root) and `Software/src/constants/Version.h`

## Repository Structure

```
OSSM-hardware/
├── Software/                    # ESP32 firmware (PlatformIO project)
│   ├── CLAUDE.md                # Firmware-specific AI assistant guide
│   ├── platformio.ini           # Build configuration (5 environments)
│   ├── src/                     # Firmware source code
│   ├── lib/StrokeEngine/        # Custom motion control library
│   ├── include/boost/sml.hpp    # Boost.SML state machine (header-only)
│   ├── test/                    # Unit tests (Unity + ArduinoFake)
│   ├── scripts/                 # Version bump automation scripts
│   ├── .clang-format            # Code formatting (Google-based, 80 col)
│   └── .editorconfig            # Editor settings (4-space indent, LF)
├── Documentation/               # Mintlify docs site (pnpm + Node.js 20)
│   ├── docs.json                # Mintlify configuration
│   ├── ossm/                    # Documentation content (MDX files)
│   └── package.json             # pnpm dependencies
├── Hardware/                    # Electronic design files
│   ├── PCB Files/               # KiCad PCB designs
│   ├── Machinable part models/  # CNC-ready part files
│   └── Servo Tools/             # Servo configuration utilities
├── Printed Parts/               # 3D printable STL/STEP files
│   ├── Actuator/                # Main actuator body + belt tensioner
│   ├── Remote/                  # Wired remote enclosure + knobs
│   ├── Mounting/                # PitClamp + PCB enclosure
│   ├── Stand/                   # 3030 extrusion base
│   ├── Toy Mounting/            # Adapters (Vac-U-Lock, flange)
│   └── OSSM Mods/              # Community modifications
├── CAD Project/                 # Full CAD assemblies (DEV + MAIN)
├── .github/workflows/           # CI/CD pipelines
├── version.json                 # Current version (semver)
└── manifest.json                # Web flasher manifest template
```

## Quick Commands

### Firmware (from `Software/` directory)

```bash
# Build
pio run -e development              # Dev build (debug level 4)
pio run -e production               # Production build (debug level 2)

# Build + Flash
pio run -e development -t upload    # Build and flash to connected ESP32

# Serial Monitor
pio run -e development -t monitor   # 115200 baud, colorized + exception decoder

# Tests
pio test -e test                    # Run unit tests (native platform)

# Static Analysis
pio check --skip-packages --fail-on-defect high -e production -f src
```

### Documentation (from `Documentation/` directory)

```bash
pnpm install                        # Install dependencies
pnpm run mint:validate              # Validate documentation
```

## CI/CD Pipelines

### On Pull Request to `main` (`.github/workflows/pull_request_action.yml`)

Runs only when `Software/` files change:
- **build** - `pio run -e production`
- **check** - `pio check` (clang-tidy, fail on high-severity defects)
- **test** - `pio test -e test`
- **check_docs** - `pnpm run mint:validate` (always runs)
- **upload_to_supabase** - Uploads firmware binary for branch-specific web flashing

### On Push to `main` (`.github/workflows/master_deploy.yml`)

- Builds production firmware and uploads to Supabase Storage (`master/` path)
- Cleans up merged branch firmware artifacts from Supabase

### Version Bump (`.github/workflows/version_bump.yml`)

- Runs on push to `main` (non-bot, non-markdown-only changes)
- Uses `Software/scripts/get_next_version.sh` to determine semver bump
- Updates `version.json` and `Software/src/constants/Version.h`
- Auto-generates changelog via Cursor CLI
- Tags and pushes version commit

### Documentation Dispatch (`.github/workflows/dispatch_docs.yml`)

- Triggers external docs repo rebuild when `Documentation/` changes

## Versioning

Semantic versioning managed by automation:
- `version.json` (root) - canonical version file
- `Software/src/constants/Version.h` - compiled into firmware
- Version bump scripts in `Software/scripts/`
- Commit message prefixes control bump type (see `get_next_version.sh`)

## Important Rules

### Safety-Critical Code

- **Homing calibration** must complete before any operation mode starts
- **Preflight check** ensures speed knob is at zero before operation
- **Emergency stop** (long press) kills motor immediately
- **BLE disconnect** must trigger gradual speed ramp-down (2s), never instant stop
- **StrokeEngine keepout boundaries** are safety-critical soft endstops
- Never bypass safety guards in the state machine

### Development Rules

- Never commit credentials, WiFi passwords, or API keys
- Format C++ code with `clang-format` (Google-based style, 80-column limit, 4-space indent)
- State machine (`src/ossm/state/machine.h`) is the single source of truth for device behavior
- Display access must use mutex protection (see `services/display.h`)
- Always verify state machine transitions when modifying device behavior
- Run `pio test -e test` before submitting firmware changes
- Run `pnpm run mint:validate` before submitting documentation changes

### Workflow

- Be opinionated but explain reasoning
- If you learn something new about this project, update the relevant CLAUDE.md
- Always verify state machine transitions when modifying device behavior
