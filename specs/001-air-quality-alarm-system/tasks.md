---

description: "Task list template for feature implementation"
---

# Tasks: Air Quality Alarm System

**Input**: Design documents from `/specs/001-air-quality-alarm-system/`

**Prerequisites**: [plan.md](./plan.md), [spec.md](./spec.md), [research.md](./research.md), [data-model.md](./data-model.md), [contracts/task-queues.md](./contracts/task-queues.md), [quickstart.md](./quickstart.md)

**Tests**: Not explicitly requested as a TDD approach. `research.md` §6 does decide to add a small PlatformIO `native` Unity suite for the safety-critical `AlarmController` logic specifically (it's the one piece with no hardware dependency and the highest edge-case risk); those tasks are included as regular implementation deliverables, not as red/green TDD gates. Sensor/display/audio/touch behavior is validated manually via `quickstart.md`.

**Organization**: Tasks are grouped by user story (from spec.md, priority order P1→P4) to enable independent implementation and testing of each story.

## Format: `[ID] [P?] [Story] Description`

- **[P]**: Can run in parallel (different files, no dependencies on incomplete tasks)
- **[Story]**: Which user story this task belongs to (US1, US2, US3, US4)
- File paths are exact, per `plan.md`'s Project Structure section

## Path Conventions

Single embedded-firmware PlatformIO project (see `plan.md`): `src/<Module>/<Module>.{h,cpp}`, shared structs under `src/DataObjects/`, native-only tests under `test/native/`. No frontend/backend split.

---

## Phase 1: Setup

**Purpose**: Add the new dependencies and scaffolding this feature needs before any module can be built.

- [X] T001 Add new library dependencies to `platformio.ini` `lib_deps` for the `upesy_wroom` env: an MH-Z19-family UART library (CO2), an I2S-capable MP3 playback library (`ESP8266Audio` or equivalent), and an SD-card access library (research.md §3, §5)
- [X] T002 [P] Add a PlatformIO `[env:native]` section to `platformio.ini` with the Unity test framework, for hardware-free unit tests of `AlarmController` (research.md §6)
- [X] T003 [P] Create `src/DataObjects/GasReading.h` defining the `Gas`, `SeverityLevel`, and `SensorStatus` enums and the `GasReading` struct (data-model.md)

**Checkpoint**: Build config and shared value types exist; nothing runtime-behavioral yet.

---

## Phase 2: Foundational (Blocking Prerequisites)

**Purpose**: Data flow (both gas sensors → classified readings), the task/queue skeleton, and a minimal audio path that every user story builds on.

**⚠️ CRITICAL**: No user story work can begin until this phase is complete.

- [X] T004 [P] Create `src/DataObjects/AlarmTypes.h` defining `AlarmPhase`, `AlarmState`, `AudioCommandType`, and `AudioCommand` structs (data-model.md)
- [X] T005 [P] Create `src/DataObjects/Queues.h` with `extern QueueHandle_t weatherQueue;` and `extern QueueHandle_t audioCommandQueue;` declarations (contracts/task-queues.md)
- [X] T006 Restructure `src/main.cpp` `setup()`: create `weatherQueue` (length 1, `WeatherData`) and `audioCommandQueue` (length 8, `AudioCommand`) via `xQueueCreate`, and spin up `AudioTask` via `xTaskCreatePinnedToCore(..., 0)` (depends on: T004, T005)
- [X] T007 Create `src/Speaker/Speaker.h`/`.cpp`: the `AudioTask` function — initializes the I2S output, loops on `xQueueReceive(audioCommandQueue, ...)`, and implements `PLAY_TONE`/`STOP_TONE` via synthesized tone; `PLAY_NOTIFICATION`/`SILENCE_ALL` are stubbed (no-op) here and completed in later phases (depends on: T004, T006)
- [X] T008 Create `src/AlarmController/AlarmController.h`/`.cpp`: pure `classify(GasReading) -> SeverityLevel` function implementing the FR-002 thresholds with the concrete FR-012 hysteresis rising/falling values from data-model.md (5% of each boundary concentration), with no I/O side effects so it's unit-testable (depends on: T003)
- [X] T009 [P] Create `src/CO2Sensor/CO2Sensor.h`/`.cpp`: initialize its `GasReading.status` to `SensorStatus::FAULT` until the first valid read (FR-016a), read the CO2 sensor over hardware UART (`Serial2`) via the MH-Z19 library, track the 3-minute post-power-on warm-up timer via `millis()`, and produce a `GasReading{gas=CO2}` with `SensorStatus::WARMING_UP`/`FAULT`/`OK` thereafter (FR-001, FR-010, FR-011) (depends on: T001, T003)
- [X] T010 [P] Create `src/COSensor/COSensor.h`/`.cpp`: initialize its `GasReading.status` to `SensorStatus::FAULT` until the first valid read (FR-016a), read the ZE07-CO sensor via `SoftwareSerial` **RX-only** on GPIO35 in Initiative Upload mode, and produce a `GasReading{gas=CO}` with `SensorStatus::FAULT`/`OK` thereafter (FR-001, FR-010; wiring rationale in research.md §4) (depends on: T003)
- [X] T011 [P] Create `test/native/test_alarm_controller/test_main.cpp`: Unity test harness scaffold that includes `AlarmController`'s pure functions and runs under `pio test -e native` (depends on: T002, T008)

**Checkpoint**: Both gas sensors produce classified `GasReading`s, `AudioTask` can play a basic tone from a command, queues exist. No user-facing alarm behavior yet — that starts in Phase 3.

---

## Phase 3: User Story 1 - Immediate alarm on dangerous gas levels (Priority: P1) 🎯 MVP

**Goal**: A Danger-level CO or CO2 reading starts a loud, distinguishable tone within 5 seconds and shows an on-screen indicator; the tone stops automatically once the reading clears.

**Independent Test**: Drive CO and CO2 readings to Danger in turn (quickstart.md Scenario 1) and confirm the tone starts within 5s, is distinguishable per gas, shows the triggering gas on-screen, and stops automatically on recovery.

### Implementation for User Story 1

- [X] T012 [P] [US1] Add per-gas `AlarmState` tracking and the `INACTIVE ↔ SOUNDING` transitions (driven by `SeverityLevel >= DANGER` with hysteresis) to `src/AlarmController/AlarmController.cpp` (FR-003, FR-004, FR-005) (depends on: T008, T004)
- [X] T013 [US1] Implement CO/CO2 audio-priority arbitration in `src/AlarmController/AlarmController.cpp`: when both gases are `SOUNDING`, only ever emit `PLAY_TONE(CO)`; emit `PLAY_TONE(CO2)`/`STOP_TONE` hand-offs as each gas's phase changes (FR-004a) (depends on: T012)
- [X] T014 [US1] Wire the 1 Hz sensor/alarm tick into `src/main.cpp`'s core-1 `loop()`: read `CO2Sensor` + `COSensor`, call `AlarmController::classify`/state-machine update, send resulting `AudioCommand`s into `audioCommandQueue` (FR-001) (depends on: T009, T010, T013, T006)
- [X] T015 [US1] Implement tone synthesis in `src/Speaker/Speaker.cpp`'s `PLAY_TONE` handler: a loud, high-frequency CO2 tone and a CO tone that's audibly distinguishable from it (FR-003, FR-004) (depends on: T007)
- [X] T016 [US1] Update `WeatherData.coIns`/`co2Ins` (or equivalent live fields) and severity-tier display styling in `src/Display/Display.cpp` from each 1 Hz tick's `GasReading`s, independent of whether an alarm is currently active (FR-009) (depends on: T014)
- [X] T017 [US1] Add on-screen severity/danger styling and a "which gas triggered" indicator to `src/Display/Display.cpp` / `lib/Display/screens`, driven from `AlarmState` (Acceptance Scenario 1.2) (depends on: T014)
- [X] T018 [US1] Add Unity tests to `test/native/test_alarm_controller/test_main.cpp` for severity classification, hysteresis (including asserting SC-004: a reading held within 5% of a boundary produces no more than one re-trigger per simulated minute), and CO/CO2 priority arbitration (depends on: T011, T013)

**Checkpoint**: User Story 1 is fully functional and independently testable (quickstart.md Scenario 1).

---

## Phase 4: User Story 2 - Graduated spoken notifications for gas levels (Priority: P2)

**Goal**: Each rising severity transition plays the correct SD-card spoken notification for that gas/level; CO2 additionally announces "all clear" on recovery to Normal (CO does not); a missing SD card/file degrades to tone-only.

**Independent Test**: Drive each gas through each severity level (quickstart.md Scenario 2) and confirm the correct clip plays per transition, the CO/CO2 recovery asymmetry holds, and a missing SD card doesn't block the tone alarm.

### Implementation for User Story 2

- [X] T019 [P] [US2] Create the static `AudioNotification` mapping table (gas, level) → SD file path in `src/DataObjects/AudioNotification.h`, including the CO2 `NORMAL` ("all clear") entry and no CO `NORMAL` entry (FR-006a, FR-006b; data-model.md)
- [X] T020 [US2] Extend `src/AlarmController/AlarmController.cpp` transition handling to emit `PLAY_NOTIFICATION(gas, level)` on every rising severity transition, and `PLAY_NOTIFICATION(CO2, NORMAL)` only when CO2 recovers from Elevated/Danger (FR-006, FR-006a, FR-006b) (depends on: T012, T019)
- [X] T021 [US2] Implement SD MP3 playback in `src/Speaker/Speaker.cpp`'s `PLAY_NOTIFICATION` handler (`AudioFileSourceSD` + `AudioGeneratorMP3` + `AudioOutputI2S`), sharing the single I2S output path so it's mutually exclusive with an active tone (FR-004a still applies) (depends on: T007)
- [X] T022 [US2] Implement missing-SD-card / missing-file fallback in `src/Speaker/Speaker.cpp`: `PLAY_NOTIFICATION` silently no-ops (no crash, no block) while `PLAY_TONE`/`STOP_TONE` continue working normally (FR-013) (depends on: T021)
- [X] T023 [US2] Add Unity tests to `test/native/test_alarm_controller/test_main.cpp` for the CO-vs-CO2 recovery-notification asymmetry and per-level transition-to-notification mapping (depends on: T011, T020)

**Checkpoint**: User Stories 1 AND 2 both work independently (quickstart.md Scenarios 1-2).

---

## Phase 5: User Story 3 - Silence an active alarm (Priority: P3)

**Goal**: A single touchscreen action silences all currently-active tone alarms at once; each gas resumes independently after 5 minutes if still at Danger, or immediately if it worsens.

**Independent Test**: Trigger an alarm (or both), silence via touchscreen, confirm immediate silence, correct 5-minute independent re-alert, and immediate resume on worsening (quickstart.md Scenario 3).

### Implementation for User Story 3

- [X] T024 [US3] Add the `SILENCED_PENDING` phase, `silencedAtMs`, and `levelWhenSilenced` fields to `AlarmState`, plus silence-all-active-alarms-at-once handling, in `src/AlarmController/AlarmController.cpp` (FR-007) (depends on: T012)
- [X] T025 [US3] Implement the 5-minute independent per-gas re-alert timer and immediate-resume-on-worsening logic in `src/AlarmController/AlarmController.cpp` (FR-008) (depends on: T024)
- [X] T026 [US3] Add a touchscreen silence control to `src/Display/Display.cpp` / `lib/Display/screens` (LVGL touch callback) that signals `AlarmController` to silence all active alarms on the next 1 Hz tick (FR-007, SC-005) (depends on: T017, T024)
- [X] T027 [P] [US3] Add Unity tests to `test/native/test_alarm_controller/test_main.cpp` for silence-all-at-once, independent 5-minute re-alert timing, and immediate-resume-on-worsening (depends on: T011, T025)

**Checkpoint**: User Stories 1, 2, AND 3 all work independently (quickstart.md Scenarios 1-3).

---

## Phase 6: User Story 4 - Alarms stay reliable during weather updates (Priority: P4)

**Goal**: WiFi connection and weather fetching never delay gas monitoring, display updates, or touch response by more than 1 second, even when the network is slow or stalled.

**Independent Test**: Force a weather update (or a slow/unreachable network) while an alarm is active or being triggered (quickstart.md Scenario 4) and confirm no delay/interruption to alarm timing, sensor readings, or touch.

### Implementation for User Story 4

- [X] T028 [US4] Create the `NetworkTask` function in `src/Tasks/NetworkTask.{h,cpp}` wrapping the existing `connectWiFi()` + weather-fetch calls, started via `xTaskCreatePinnedToCore(..., 0)` (research.md §1) (depends on: T006)
- [X] T029 [US4] Update `src/WeatherApi/WeatherApi.cpp` / `src/WeatherService/WeatherService.cpp`: remove the blocking fetch call from the core-1 `loop()` path, publish results into `weatherQueue` via `xQueueOverwrite()` from `NetworkTask` instead, and remove the now-resolved `// TODO: Move to queue and run in a separate thread` comment (depends on: T028)
- [X] T030 [US4] Update `src/main.cpp` core-1 `loop()`: replace the direct `loopWeather()` call with a non-blocking `xQueuePeek(weatherQueue, ..., 0)` each tick to refresh outdoor-weather display fields (FR-014, FR-015) (depends on: T029, T014)
- [ ] T031 [US4] Run quickstart.md Scenario 4 manually against hardware (slow/unreachable network during an active alarm) and confirm SC-003's ≤1s bound holds

**Checkpoint**: All four user stories work independently (quickstart.md Scenarios 1-4).

---

## Phase 7: Polish & Cross-Cutting Concerns

**Purpose**: Remaining edge-case requirements that span stories, plus final end-to-end validation.

- [X] T032 [P] Add sensor-fault/invalid-reading on-screen distinction (separate from any severity styling) to `src/Display/Display.cpp` for both gases (FR-010)
- [X] T033 [P] Add the CO2 "warming up" on-screen indicator to `src/Display/Display.cpp`, active during the 3-minute warm-up window (FR-011) (depends on: T009)
- [X] T034 [P] Add the "both CO and CO2 elevated/danger" on-screen indicator to `src/Display/Display.cpp` so neither condition is hidden by the other (FR-017)
- [X] T035 Confirm/implement restart-recovery behavior in `src/AlarmController/AlarmController.cpp`: all `AlarmState`s initialize to `INACTIVE` (no persisted state) and are re-derived from the first live post-boot `GasReading` (FR-016); confirm the FAULT-until-first-reading display from T009/T010 (FR-016a) is visible on-screen during that window via the T032 fault indicator (depends on: T014, T009, T010, T032)
- [ ] T036 Run quickstart.md Scenario 5 manually against hardware (power-cycle during an active Danger condition) and confirm re-alarm behavior (SC-006)
- [X] T037 [P] Document final GPIO pin assignments (I2C 32/25 existing, CO2 UART pins, CO software-serial RX pin, I2S pins/amp) as comments in the relevant sensor/speaker source files, resolving the open item in research.md §5
- [ ] T038 Run the full quickstart.md validation pass (Scenarios 1-5) end-to-end before considering the feature done
- [ ] T039 Run quickstart.md Scenario 6 (24-hour continuous operation, toggling connectivity mid-run) against hardware and confirm SC-007 holds (depends on: T031, T038)

---

## Dependencies & Execution Order

### Phase Dependencies

- **Setup (Phase 1)**: No dependencies — start immediately.
- **Foundational (Phase 2)**: Depends on Setup — BLOCKS all user stories.
- **User Story 1 (Phase 3)**: Depends on Foundational only.
- **User Story 2 (Phase 4)**: Depends on Foundational + US1's `AlarmState`/transition plumbing (T012) and `AudioTask` (T007) — extends rather than duplicates them.
- **User Story 3 (Phase 5)**: Depends on Foundational + US1's `AlarmState` (T012) and on-screen indicator (T017).
- **User Story 4 (Phase 6)**: Depends on Foundational + US1's sensor loop (T014), since its independent test requires an active alarm to observe reliability against.
- **Polish (Phase 7)**: Depends on the user stories whose requirements it finishes (noted per task).

This feature's stories are intentionally layered (each priority builds on the alarm/state plumbing the previous one introduced, per spec.md's own "Why this priority" notes) rather than fully parallel-independent — US2/US3/US4 each *extend* `AlarmController`/`AudioTask` rather than owning separate files, so true concurrent multi-developer work on US2+US3+US4 simultaneously would hit merge conflicts in `AlarmController.cpp`. Sequential P1→P4 delivery is recommended.

### Parallel Opportunities

- Setup: T002, T003 in parallel (T001 touches the same `platformio.ini` as T002, do that one first).
- Foundational: T004, T005 in parallel; then T009, T010, T011 in parallel once their dependencies land.
- Within US1: T012 can start as soon as Foundational lands; T015 (Speaker tone synthesis) can proceed in parallel with T012/T013 (AlarmController logic) since they're different files, converging at T014. T016 and T017 both touch `Display.cpp` — sequence them rather than running in parallel with each other.
- Polish: T032, T033, T034, T037 are independent `Display.cpp`-adjacent edits — coordinate if one person, or split across contributors.

---

## Parallel Example: Foundational Phase

```bash
# After T003/T004/T005 land, these have no interdependencies:
Task: "Create src/CO2Sensor/CO2Sensor.h/.cpp: UART read + 3-minute warm-up timer"
Task: "Create src/COSensor/COSensor.h/.cpp: SoftwareSerial RX-only read"
Task: "Create test/native/test_alarm_controller/test_main.cpp Unity harness scaffold"
```

---

## Implementation Strategy

### MVP First (User Story 1 Only)

1. Complete Phase 1 (Setup) + Phase 2 (Foundational).
2. Complete Phase 3 (User Story 1).
3. **STOP and VALIDATE**: run quickstart.md Scenario 1 against real hardware.
4. This alone delivers the core safety promise (tone alarm on Danger) even before spoken notifications, silence, or network-reliability hardening exist.

### Incremental Delivery

1. Setup + Foundational → sensors and audio plumbing exist.
2. + US1 → tone alarm works end-to-end (MVP, quickstart Scenario 1).
3. + US2 → spoken notifications layered on (quickstart Scenario 2).
4. + US3 → silence/re-alert layered on (quickstart Scenario 3).
5. + US4 → network-reliability hardening confirmed (quickstart Scenario 4).
6. + Polish → remaining edge-case indicators + restart recovery (quickstart Scenario 5) + 24-hour soak validation (quickstart Scenario 6).

### Parallel Team Strategy

With multiple developers:

1. Team completes Setup + Foundational together.
2. Once Foundational is done, User Story 1 must land first (it owns the `AlarmController`/`AudioTask`/`Display.cpp` plumbing every later story extends).
3. Once US1 lands, US2/US3/US4 can proceed with lighter coordination, but expect to serialize edits to `AlarmController.cpp`/`Speaker.cpp`/`Display.cpp` since they're shared files.

---

## Notes

- [P] tasks touch different files with no incomplete-task dependency.
- [Story] labels map each task to its spec.md user story for traceability.
- Because `AlarmController.cpp`/`Speaker.cpp`/`Display.cpp` are extended (not duplicated) across US1→US4, treat "independently testable" as "testable once its own phase and prerequisite phases are done," not "buildable by four developers with zero coordination."
- Commit after each task or logical group.
- Stop at any checkpoint to validate that story's quickstart.md scenario before moving on.
