#ifndef ALARM_CONTROLLER_H
#define ALARM_CONTROLLER_H

#include <vector>
#include <cstdint>
#include "DataObjects/GasReading.h"
#include "DataObjects/AlarmTypes.h"

// Owns all alarm/severity decision logic (FR-002 through FR-008, FR-011,
// FR-012, FR-016) for both gases. Deliberately framework-free (no Arduino.h,
// no FreeRTOS, no millis()/direct I/O) so it can run under the PlatformIO
// `native` Unity environment as well as on-device. Callers pass in the
// current time (nowMs) and drain the AudioCommands this class produces onto
// audioCommandQueue themselves (see contracts/task-queues.md).
class AlarmController {
public:
    AlarmController();

    // Pure FR-002 classification with FR-012 hysteresis (concrete thresholds
    // in data-model.md). currentLevel selects which threshold (rising vs.
    // falling) applies, so a reading oscillating within the hysteresis band
    // cannot flip back and forth (SC-004).
    static SeverityLevel classify(Gas gas, float ppm, SeverityLevel currentLevel);

    // Advances the state machine by one 1 Hz tick for both gases. A gas whose
    // reading.status != OK (SensorStatus::FAULT or WARMING_UP) is skipped
    // entirely for this tick — it neither triggers nor suppresses an alarm
    // (edge case in spec.md), and its stored severity level is left
    // untouched. Any resulting AudioCommands are appended to outCommands.
    void update(const GasReading& coReading, const GasReading& co2Reading,
                uint32_t nowMs, std::vector<AudioCommand>& outCommands);

    // FR-007: silences every currently-SOUNDING alarm at once. No-ops (emits
    // nothing) if neither gas is currently sounding.
    void silenceAll(uint32_t nowMs, std::vector<AudioCommand>& outCommands);

    const AlarmState& state(Gas gas) const { return gas == Gas::CO ? co_ : co2_; }
    SeverityLevel level(Gas gas) const { return gas == Gas::CO ? coLevel_ : co2Level_; }

private:
    static constexpr uint32_t kReAlertDelayMs = 5UL * 60UL * 1000UL; // FR-008

    AlarmState co_ = AlarmState(Gas::CO);
    AlarmState co2_ = AlarmState(Gas::CO2);
    SeverityLevel coLevel_ = SeverityLevel::NORMAL;
    SeverityLevel co2Level_ = SeverityLevel::NORMAL;

    bool audioActive_ = false;
    Gas activeAudioGas_ = Gas::CO;

    void updateGas(AlarmState& state, SeverityLevel& storedLevel, const GasReading& reading,
                   uint32_t nowMs, std::vector<AudioCommand>& outCommands);
    void arbitrateAudioPriority(std::vector<AudioCommand>& outCommands); // FR-004a
};

#endif
