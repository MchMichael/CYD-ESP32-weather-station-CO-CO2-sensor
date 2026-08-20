# Implementation Plan: Air Quality Alarm System

**Branch**: `001-air-quality-alarm-system` | **Date**: 2026-08-20 | **Spec**: [spec.md](./spec.md)

**Input**: Feature specification from `/specs/001-air-quality-alarm-system/spec.md`

## Summary

Add CO and CO2 gas monitoring with tone + spoken (SD-card MP3) alarms to the existing ESP32 CYD weather station, without letting the existing online weather fetch ever block gas monitoring, the display, or the touchscreen. Sensor sampling runs at 1 Hz (clarified). Severity classification (Normal/Elevated/Danger) uses fixed thresholds with hysteresis; CO holds audio priority over CO2 on the single shared speaker when both are at Danger, a single touchscreen action silences all active alarms at once, each gas re-alerts independently after 5 minutes, and CO2 additionally has a spoken "all clear" on recovery to Normal (CO does not). Architecturally this requires finishing the network-isolation work already flagged with a `TODO` in the codebase (`WeatherApi.cpp`): move WiFi/weather fetching onto a dedicated FreeRTOS task on core 0, communicating with the existing core-1 loop via a queue, and add a second, non-blocking audio task so MP3 playback (which can run for seconds) never stalls the 1 Hz sensor cadence or LVGL/touch responsiveness.

## Technical Context

**Language/Version**: C++17 (Arduino framework, arduino-esp32 core), PlatformIO build system

**Primary Dependencies**: Existing — LVGL 8.3.11, LovyanGFX 1.2.24, ArduinoJson 7.2.2, Adafruit BME280 Library 2.3.0. New — an MH-Z19-family UART library for CO2 (`wifwaf/MH-Z19`), a small hand-rolled UART frame parser for the ZE07-CO sensor (Winsen protocol; no well-maintained Arduino library exists), an I2S-capable MP3 decoding/playback library for the SD-card notifications (`earlephilhower/ESP8266Audio`), a software-serial library for the CO sensor's RX-only line (`plerup/EspSoftwareSerial`), and the Arduino core's bundled `SD` library (SPI) for the notification files. FreeRTOS (bundled with the ESP32 Arduino core) supplies the tasks/queues.

**Storage**: SD card (SPI) holding pre-provisioned spoken-notification MP3 files, one per (gas, severity-transition); no database.

**Testing**: No test framework currently wired into the project (`test/` is an empty placeholder). Add a PlatformIO `native` test environment running Unity for the pure-logic pieces that don't need hardware — severity classification, hysteresis, alarm state machine, CO/CO2 audio-priority arbitration, silence/re-alert timing. Sensor I/O, display, audio, and touch are validated manually via `quickstart.md` since they require the physical board.

**Target Platform**: ESP32 WROOM-32 (`upesy_wroom` board def), 3.5" 480×320 touchscreen ("CYD"-style, driven via LovyanGFX/LVGL), dual-core (PRO_CPU/APP_CPU)

**Project Type**: Single embedded firmware project (one PlatformIO environment)

**Performance Goals**: 1 Hz gas/environment sampling (clarified); alarm tone starts ≤5s after a Danger reading (SC-001); gas monitoring/alarm never delayed >1s by a concurrent or stalled weather update (SC-003); touchscreen (including silence) stays responsive at all times regardless of network state (FR-015).

**Constraints**: Network I/O (WiFi connect + weather HTTP fetch) must never block gas sensing, display updates, or touch handling (FR-014/FR-015) — requires moving it off the core-1 loop task onto its own FreeRTOS task/core, communicating via a queue (this was already flagged as a `TODO` in `WeatherApi.cpp`). The tone alarm and MP3 notifications share one onboard speaker and are mutually exclusive at any instant (FR-004a). SD card may be missing/unreadable or a specific file missing at any time and must degrade to tone-only (FR-013). CO2 sensor needs a 3-minute warm-up before its readings are trusted (FR-011, clarified). Two of the CO sensor's assigned GPIOs (35, 39) are ESP32 **input-only** pins — see Research for the resulting wiring implication.

**Scale/Scope**: Single always-on device, single occupant-facing UI, no multi-user/networked scale concerns. New/changed modules: `CO2Sensor`, `COSensor` (currently empty stub dirs), `AlarmController` (new — severity/hysteresis/state machine), `Speaker` (currently empty stub — becomes the audio task: tones + MP3), a small `Tasks`/queue wiring layer, plus `Display` and `main.cpp` changes to wire it together.

## Constitution Check

*GATE: Must pass before Phase 0 research. Re-check after Phase 1 design.*

`.specify/memory/constitution.md` is still the unfilled template (no principles have been ratified for this project — all placeholder tokens like `[PRINCIPLE_1_NAME]` are still literal). There are no ratified gates to check against, so this gate is **N/A by absence of constitution content**, not a pass earned by compliance. Nothing here blocks Phase 0. If the user ratifies a real constitution later, this feature should be re-checked against it.

**Post-Phase-1 re-check**: Constitution still unfilled after design (research.md/data-model.md/contracts/quickstart.md introduced no new project-wide governance decisions, only feature-scoped architecture). Still N/A; no re-check findings to report.

## Project Structure

### Documentation (this feature)

```text
specs/001-air-quality-alarm-system/
├── plan.md              # This file (/speckit-plan command output)
├── research.md          # Phase 0 output (/speckit-plan command)
├── data-model.md         # Phase 1 output (/speckit-plan command)
├── quickstart.md        # Phase 1 output (/speckit-plan command)
├── contracts/           # Phase 1 output (/speckit-plan command)
│   └── task-queues.md
└── tasks.md             # Phase 2 output (/speckit-tasks command - NOT created by /speckit-plan)
```

### Source Code (repository root)

This is a single embedded-firmware PlatformIO project (no frontend/backend split, no mobile target). Existing layout, plus the new/changed pieces this feature adds:

```text
src/
├── main.cpp                     # CHANGED: creates weatherQueue/audioCommandQueue and
│                                 #   spins up NetworkTask + AudioTask (both core 0) as
│                                 #   FreeRTOS tasks; core-1 Arduino loop() keeps doing
│                                 #   LVGL + becomes the 1 Hz sensor/alarm tick
├── Tasks/NetworkTask.{h,cpp}     # NEW: wraps connectWiFi() + weather fetch, runs on core 0
│                                 #   (single committed location, see research.md §1)
├── WiFi/WiFiManager.{h,cpp}      # unchanged (existing, .env-configurable SSID/pass)
├── WeatherApi/WeatherApi.{h,cpp} # unchanged logic; call site moves into NetworkTask
├── WeatherService/               # unchanged
├── WeatherSensor/                # CHANGED: BME280 read stays here (unchanged I2C pins 32/25)
├── CO2Sensor/CO2Sensor.{h,cpp}   # NEW (dir already exists, empty): UART read + warm-up timer
├── COSensor/COSensor.{h,cpp}     # NEW (dir already exists, empty): UART/software-serial read
├── AlarmController/              # NEW: severity classification, hysteresis, per-gas alarm
│   └── AlarmController.{h,cpp}   #   state machine, CO/CO2 audio-priority arbitration,
│                                 #   silence + 5-minute re-alert timers (FR-002/004a/007/008)
├── Speaker/Speaker.{h,cpp}       # NEW (dir already exists, empty): AudioTask — tone
│                                 #   generation + SD MP3 playback, driven by a command queue
├── DataObjects/
│   ├── WeatherData.h             # unchanged (already has coIns/co2Ins fields)
│   ├── GasReading.h              # NEW: {gas, ppm, status, level, timestamp}
│   ├── AlarmTypes.h              # NEW: AlarmPhase/AlarmState + AudioCommandType/
│   │                             #   AudioCommand (queue message MainTask(core1) → AudioTask)
│   └── Queues.h                  # NEW: extern QueueHandle_t declarations
└── Display/Display.{h,cpp}       # CHANGED: severity color-coding, sensor-fault/warm-up
                                   #   badges, dual-alert (CO+CO2) banner, silence button
                                   #   touch callback → pushes to AudioTask's queue

lib/Display/                      # unchanged generated LVGL UI (SquareLine Studio);
                                   #   ui_coIns/ui_co2Ins labels already exist, will gain
                                   #   severity styling driven from Display.cpp

test/
└── native/                       # NEW: PlatformIO `native` env, Unity tests for
                                   #   AlarmController logic (no hardware required)
```

**Structure Decision**: Keep the existing single-firmware PlatformIO layout (`src/<Module>/<Module>.{h,cpp}` per feature area, `DataObjects/` for shared plain structs). Reuse the two already-created empty stub directories (`src/CO2Sensor`, `src/COSensor`) and the empty `src/Speaker` stub rather than renaming/restructuring anything. Add one new module directory (`AlarmController`), a new `Tasks/NetworkTask.{h,cpp}` (the single, committed location for the network-isolation task — not `main.cpp`), and a small `Queues.h`/`GasReading.h`/`AlarmTypes.h` set of headers under `DataObjects/` to carry the FreeRTOS queue contracts described in `contracts/task-queues.md`. No `contracts/` for an external API is needed since this firmware has no external consumers — instead `contracts/task-queues.md` documents the inter-task queue message contracts, which is the actual interface boundary in this project.

## Complexity Tracking

> Fill ONLY if Constitution Check has violations that must be justified

| Violation | Why Needed | Simpler Alternative Rejected Because |
|-----------|------------|-------------------------------------|
| Introducing 2 additional FreeRTOS tasks + 2 queues (`NetworkTask`, `AudioTask`, `weatherQueue`/`audioCommandQueue`) beyond the current flat `loop()` | FR-014/FR-015 require gas monitoring, display, and touch to never be delayed by network I/O, and MP3 playback can block for seconds — both are on the safety-critical path and can't share a task with anything that must stay responsive at 1 Hz/touch-latency | Keeping everything in one `loop()` (current state) was already flagged as insufficient by the codebase's own `TODO` comment in `WeatherApi.cpp`; a single task cannot simultaneously block on HTTP/I2S-MP3-playback and guarantee ≤1s sensor/touch latency (SC-003) |

*No constitution principles exist to violate (see Constitution Check above); this table justifies the one piece of architectural complexity the spec's non-functional requirements force regardless.*
