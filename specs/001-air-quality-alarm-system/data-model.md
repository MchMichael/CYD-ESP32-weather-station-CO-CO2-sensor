# Phase 1 Data Model: Air Quality Alarm System

Entities below map directly to the spec's Key Entities section, expressed as the C++ structs/enums that will live under `src/DataObjects/`. Existing entities (`WeatherData`) are noted as unchanged.

## Gas (enum)

```cpp
enum class Gas { CO, CO2 };
```

## SeverityLevel (enum)

Per FR-002. Three tiers only — sensor-fault and warm-up are tracked separately via `SensorStatus`, not as a fourth severity tier, so they can't be confused with a real reading.

```cpp
enum class SeverityLevel { NORMAL, ELEVATED, DANGER };
```

Thresholds (FR-002, unchanged by clarification):
| Gas | Normal | Elevated | Danger |
|---|---|---|---|
| CO | < 9 ppm | 9–25 ppm | > 25 ppm |
| CO2 | < 800 ppm | 800–1500 ppm | > 1500 ppm |

Hysteresis (FR-012): each boundary's falling threshold is offset from its rising threshold by **5% of the boundary concentration** — directly matching SC-004's "within 5% of a boundary" band so a reading oscillating inside that band cannot re-trigger more than once/minute. Concretely:

| Gas | Boundary | Rising threshold | Falling threshold |
|---|---|---|---|
| CO | Normal → Elevated | 9 ppm | 8.55 ppm |
| CO | Elevated → Danger | 25 ppm | 23.75 ppm |
| CO2 | Normal → Elevated | 800 ppm | 500 ppm ¹ |
| CO2 | Elevated → Danger | 1500 ppm | 1425 ppm |

¹ Deliberate exception to the 5% rule: once CO2 reaches Elevated, ventilation is considered finished only below 500 ppm (near outdoor air), so the status stays Elevated and the FR-006b "all clear" plays only then.

A reading must cross back below the *falling* threshold to drop a level, and above the *rising* threshold to enter one — this is the concrete implementation of FR-012 that `AlarmController::classify` must apply.

## SensorStatus (enum)

Captures the edge cases in FR-010/FR-011 without overloading `SeverityLevel`.

```cpp
enum class SensorStatus { OK, FAULT, WARMING_UP };
```

- `WARMING_UP` applies only to CO2, for 3 minutes after power-on (FR-011, clarified).
- `FAULT` means "disconnected/invalid reading" (FR-010) for either gas; a `FAULT` reading must not be classified into a `SeverityLevel` for alarm purposes (edge case in spec).
- Both `CO2Sensor`/`COSensor` MUST initialize their in-memory `GasReading.status` to `FAULT` at boot, before either sensor has produced its first valid read — this reuses the FR-010 fault display rather than a fourth "unknown" state, so the display never shows a blank/zero/stale value in that window (FR-016a).

## GasReading

```cpp
struct GasReading {
    Gas gas;
    float ppm;                 // meaningless if status != OK
    SensorStatus status;
    SeverityLevel level;       // valid only when status == OK
    uint32_t timestampMs;      // millis() at sample time
};
```

Produced by `COSensor`/`CO2Sensor` once per 1 Hz tick (FR-001, clarified) and classified by `AlarmController` (FR-002).

## AlarmState

One instance per `Gas`, owned exclusively by `AlarmController` (see research.md §2 — `AudioTask` does not keep its own copy).

```cpp
enum class AlarmPhase { INACTIVE, SOUNDING, SILENCED_PENDING };

struct AlarmState {
    Gas gas;
    AlarmPhase phase;
    uint32_t startedAtMs;           // when this alarm instance first began sounding
    uint32_t silencedAtMs;          // valid only when phase == SILENCED_PENDING
    SeverityLevel levelWhenSilenced; // valid only when phase == SILENCED_PENDING
};
```

State transitions (from FR-003–FR-008, FR-004a):
- `INACTIVE → SOUNDING`: reading crosses into Danger (with hysteresis applied).
- `SOUNDING → INACTIVE`: reading drops back below Danger (hysteresis applied) — FR-005.
- `SOUNDING → SILENCED_PENDING`: user silences via touchscreen — FR-007 (applies to **both** gases' `AlarmState` at once if both are `SOUNDING`, per clarification).
- `SILENCED_PENDING → SOUNDING`: either 5 minutes elapse while still ≥ Danger (FR-008), or the reading worsens past `levelWhenSilenced` (immediate, FR-008).
- `SILENCED_PENDING → INACTIVE`: reading drops back below Danger while silenced.
- On restart/power loss: all `AlarmState` reset to `INACTIVE` in memory, then immediately re-derived from the first live `GasReading` — no state is persisted across restarts (FR-016).

Audio priority (FR-004a, derived, not stored): at any instant, if both gases are `SOUNDING`, CO's tone is the one actually commanded to `AudioTask`; CO2's `AlarmState` stays `SOUNDING` "silently" until CO's phase leaves `SOUNDING`.

## AudioNotification (static mapping, not persisted at runtime)

```cpp
struct AudioNotification {
    Gas gas;
    SeverityLevel level;        // level being entered (or, for CO2 recovery, NORMAL)
    const char* sdFilePath;
};
```

Per clarification: CO has entries only for `ELEVATED` and `DANGER` (rising transitions); CO2 has entries for `ELEVATED`, `DANGER`, **and** `NORMAL` (the recovery "all clear" clip). Missing file/SD card → `AlarmController` still issues the tone command; the notification command is simply skipped (FR-013).

## AudioCommand (queue message, MainTask/core1 → AudioTask/core0)

```cpp
enum class AudioCommandType { PLAY_TONE, STOP_TONE, PLAY_NOTIFICATION, SILENCE_ALL };

struct AudioCommand {
    AudioCommandType type;
    Gas gas;                    // meaningful for PLAY_TONE / PLAY_NOTIFICATION
    SeverityLevel level;        // meaningful for PLAY_NOTIFICATION only
};
```

`AlarmState` (above) and `AudioCommand` are the two structs declared in `src/DataObjects/AlarmTypes.h` — there is no separate "AlarmEvent" type. See `contracts/task-queues.md` for the full queue contract.

## IndoorEnvironmentReading — unchanged

Already represented by the existing `WeatherData.temperatureIn/pressureIn/humidityIn` fields (`src/DataObjects/WeatherData.h`). Not modified by this feature beyond sharing the same 1 Hz sensor-loop timing as gas readings.

## OutdoorWeatherData — unchanged

Already represented by the existing `WeatherData.temperatureOut/feelsLikeOut/tempMaxOut/tempMinOut/uvOut/weatherOut` fields. Not modified by this feature beyond moving its fetch off the core-1 loop (research.md §1).

Note: `WeatherData` already has `coIns`/`co2Ins` float fields — these are populated from `GasReading.ppm` for display purposes (`Display.cpp` already renders `ui_coIns`/`ui_co2Ins` labels); `GasReading`/`AlarmState` remain the source of truth for severity/alarm logic, `WeatherData.coIns/co2Ins` is just the display-facing projection.
