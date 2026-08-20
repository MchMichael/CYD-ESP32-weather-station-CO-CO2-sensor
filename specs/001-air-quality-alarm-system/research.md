# Phase 0 Research: Air Quality Alarm System

## 1. Task/core split for network isolation (FR-014, FR-015)

**Decision**: Move WiFi connection + weather HTTP fetch into a dedicated FreeRTOS task pinned to core 0 (`NetworkTask`), created via `xTaskCreatePinnedToCore`. The existing `loop()` (Arduino's default task, pinned to core 1) keeps LVGL rendering, touch handling, and becomes the 1 Hz gas/environment sampling tick. `NetworkTask` publishes results into a length-1 "mailbox" queue (`xQueueOverwrite`/`xQueuePeek`) that `loop()` drains non-blockingly each tick.

**Rationale**: `WeatherApi.cpp` already contains `// TODO: Move to queue and run in a separate thread to avoid blocking the main loop` — this is pre-existing, acknowledged technical debt, not a new idea. The ESP32 Arduino core's WiFi/BT driver already lives on core 0 internally, but the blocking `HTTPClient` call itself still runs on whatever task invokes it — today that's the core-1 `loop()` task, so an HTTP call currently *does* stall sensor reads, LVGL, and touch for its full duration. Pinning the fetch to its own core-0 task removes that stall entirely, satisfying FR-014/FR-015 and SC-003 (≤1s impact).

**Alternatives considered**:
- *Leave HTTP call in `loop()` but shrink `weatherDataLoopCount` polling interval / add a manual `yield()`*: doesn't remove the blocking duration of a single slow/stalled request, so SC-003 (1s bound) could still be violated by one bad request.
- *Use `AsyncHTTPRequest` (non-blocking HTTP) instead of a second task*: avoids a task but still requires a state machine polled from `loop()`, adds a third-party async HTTP dependency, and doesn't generalize to the audio-task problem below (MP3 decode isn't an HTTP call). A task+queue is the one mechanism that solves both.

## 2. Audio playback isolation (FR-004a, FR-013, SC-003)

**Decision**: Add a second FreeRTOS task, `AudioTask`, also pinned to core 0 (alongside `NetworkTask` — both are bursty/intermittent, core 1 stays dedicated to the deterministic 1 Hz sensing + UI loop). `AudioTask` is a "dumb player": it owns no alarm business logic, just consumes commands (`PLAY_TONE(gas)`, `STOP_TONE`, `PLAY_NOTIFICATION(gas, level)`, `SILENCE_ALL`) from a queue and drives the speaker. All severity/hysteresis/priority/silence/re-alert *decisions* stay in `AlarmController`, running synchronously inside the core-1 loop where the 1 Hz cadence and gas readings already live.

**Rationale**: A tone alarm can be started as a fire-and-forget I2S/DAC waveform (near-instant), but MP3 decode+playback of a spoken notification can run for a couple of seconds — long enough to blow the 1s SC-003 budget if it ran inline in the sensor loop, and long enough to make the touchscreen feel unresponsive if it ran inline in the LVGL loop. Splitting player mechanics (AudioTask) from alarm decision logic (AlarmController) keeps the state machine single-threaded and easy to test natively (see §5) while keeping playback off the time-critical path.

**Alternatives considered**:
- *Run MP3 playback inline in `loop()` between sensor reads*: directly violates SC-003 and FR-015 for the duration of any notification playback.
- *Give AudioTask its own alarm state (mirroring AlarmController)*: rejected — two copies of alarm state risk drifting out of sync (e.g., which gas currently has audio priority); a single owner (AlarmController) issuing commands to a stateless player is simpler and matches FR-004a's single-speaker arbitration rule.

## 3. CO2 sensor library (MH-Z19-family, UART)

**Decision**: Use hardware UART (`Serial2`) with an MH-Z19 Arduino library for range-checked ppm reads and to detect the sensor's own error/fault codes (mapped to `SensorStatus::FAULT`, FR-010). Track the 3-minute warm-up (clarified) with a simple `millis()`-based timer started at `setup()`/power-on, independent of any sensor "ready" signal, since MH-Z19 units don't reliably self-report warm-up completion.

**Rationale**: MH-Z19 speaks a well-documented, stable UART protocol; an existing library avoids re-implementing checksum/command framing. Hardware UART (vs. software serial) is preferred for this sensor since a spare hardware UART is available and CO2 accuracy/latency benefits from reliable byte timing.

**Alternatives considered**: Bit-banged software serial for CO2 too — rejected, no need to spend a software-serial pin pair when a hardware UART is free, and hardware UART is more timing-reliable for a safety-relevant reading.

## 4. CO sensor (ZE07-CO) wiring — GPIO35/39 are input-only

**Decision**: Wire the ZE07-CO in its UART **Initiative (Q&A) Upload** mode, which only requires the sensor's TX line into the ESP32's RX pin — the ESP32 never needs to transmit commands to the sensor in this mode. Use GPIO35 as the `SoftwareSerial`/`EspSoftwareSerial` **RX** pin. GPIO39 is not usable as a serial TX pin (see rationale) and is not needed for this mode; leave it unconnected or repurpose it later only for another read-only signal if needed.

**Rationale**: GPIO32-39 on the ESP32 (including 35 and 39) are **input-only** — they have no output driver and cannot be configured as a UART/SoftwareSerial TX pin. As specified, "CO connected to pins 35 and 39" cannot support a bidirectional software-serial link. The ZE07-CO's default Initiative Upload mode pushes readings continuously without needing host commands, so an RX-only connection on one input-only pin is sufficient and requires no rewiring beyond what's already planned — this is a firmware-only accommodation, not a hardware change. **Flag for the user**: if Q&A (host-polled) mode is actually needed, GPIO39 cannot serve as TX and a different, output-capable GPIO must be used instead.

**Alternatives considered**: Treating this as blocking and stopping planning to ask — rejected; the fix (use Initiative Upload mode, RX-only) is a firmware configuration choice already supported by the sensor's default mode, doesn't require new hardware, and is called out explicitly here so it can be caught during hardware bring-up rather than silently assumed.

## 5. MP3 playback + SD library

**Decision**: Use an I2S-output-capable audio library (`ESP8266Audio`-style: `AudioFileSourceSD` + `AudioGeneratorMP3` + `AudioOutputI2S`) for SD-card MP3 playback, and generate the alarm tones through the same I2S output path (synthesized square/sine wave) rather than a second audio mechanism, since FR-004a requires the tone and MP3 notifications to be mutually exclusive on one physical speaker anyway — one output path keeps that exclusivity trivial to enforce (AudioTask just never runs two sources at once).

**Rationale**: Reusing one output path for both tone and MP3 avoids needing to coordinate two separate audio peripherals (e.g., PWM buzzer + separate I2S DAC) for mutual exclusion.

**Alternatives considered**: Simple PWM/`ledc` tone generation on a separate GPIO from the I2S MP3 output — rejected, since two independent audio paths would need explicit software mutual-exclusion to satisfy FR-004a instead of getting it for free, and doubles the amplifier/wiring hardware needed.

**Open item for hardware bring-up (not blocking design)**: exact I2S pin assignment and amplifier part (e.g., MAX98357A) for the "onboard speaker" are not specified anywhere in the codebase or spec; `tasks.md`/hardware bring-up should confirm actual wiring against whatever amp board is used.

## 6. Testing approach

**Decision**: Add a PlatformIO `native` build environment with the Unity test framework (bundled with PlatformIO) to unit-test `AlarmController`'s pure logic — severity classification against FR-002 thresholds, hysteresis (FR-012), CO-priority arbitration (FR-004a), silence-all + independent 5-minute re-alert timers (FR-007/FR-008), and CO-vs-CO2 recovery-notification asymmetry (FR-006a/FR-006b) — without needing the physical board. Sensor drivers, display, audio playback, and touch input are validated manually per `quickstart.md`.

**Rationale**: The alarm state machine is the highest-risk, highest-value-to-test logic in this feature (safety-critical, many edge cases already enumerated in the spec) and has no hardware dependency if written as pure functions/classes operating on `GasReading`/`AlarmState` structs. Everything else in this feature is inherently hardware-in-the-loop.

**Alternatives considered**: No automated tests, manual-only validation — rejected given this is explicitly a safety feature with several timing/priority edge cases (spec's own Edge Cases section) that are easy to regress silently.
