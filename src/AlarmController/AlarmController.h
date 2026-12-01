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

    // Advances the state machine by one 1 Hz tick for both gases.
    // OK readings go through a median-of-3 spike filter before
    // classification. A gas whose reading.status != OK (FAULT/WARMING_UP)
    // can't trigger or clear an alarm and keeps its stored level, BUT time
    // still runs: a silenced alarm re-alerts after 5 min even if the sensor
    // has dropped out meanwhile (fail-safe: last known level was DANGER),
    // and a CO sensor that stays in FAULT emits periodic trouble CHIRPs.
    // Any resulting AudioCommands are appended to outCommands.
    void update(const GasReading& coReading, const GasReading& co2Reading,
                uint32_t nowMs, std::vector<AudioCommand>& outCommands);

    // FR-007: silences every currently-SOUNDING alarm at once. Also hushes
    // CO trouble chirps for kTroubleHushMs. Emits nothing if neither gas is
    // currently sounding.
    void silenceAll(uint32_t nowMs, std::vector<AudioCommand>& outCommands);

    // Call when an emitted AudioCommand could not be delivered (e.g.
    // audioCommandQueue was full). Forces the next update() to re-emit the
    // current desired tone state (PLAY_TONE or STOP_TONE) even if nothing
    // changed, so a single dropped command can't leave the speaker silent
    // during a DANGER alarm (or stuck sounding after it cleared).
    void invalidateAudioState() { audioKnown_ = false; }

    // True while SILENCE would have an effect: an alarm tone is sounding or
    // CO trouble chirps are due (fault past grace, not hushed).
    bool canSilence() const {
        return co_.phase == AlarmPhase::SOUNDING || co2_.phase == AlarmPhase::SOUNDING ||
               troubleAudible_;
    }

    const AlarmState& state(Gas gas) const { return gas == Gas::CO ? co_ : co2_; }
    SeverityLevel level(Gas gas) const { return gas == Gas::CO ? coLevel_ : co2Level_; }

private:
    static constexpr uint32_t kReAlertDelayMs = 5UL * 60UL * 1000UL; // FR-008
    // CO trouble signal. Grace period skips the boot window before the
    // first frame and brief glitches; then one chirp every 30 s.
    static constexpr uint32_t kTroubleGraceMs = 60UL * 1000UL;
    static constexpr uint32_t kChirpIntervalMs = 30UL * 1000UL;
    static constexpr uint32_t kTroubleHushMs = 60UL * 60UL * 1000UL;

    // Median of the last three OK samples; reset on any non-OK reading so
    // pre-fault values never mix with post-fault ones. Until the window is
    // full the latest sample is used as-is.
    struct Median3Filter {
        float samples[3] = {0.0f, 0.0f, 0.0f};
        int count = 0;
        int next = 0;
        void reset() { count = 0; next = 0; }
        float push(float ppm);
    };
    Median3Filter coFilter_;
    Median3Filter co2Filter_;

    bool coFaulted_ = false;
    uint32_t coFaultSinceMs_ = 0;
    uint32_t lastChirpMs_ = 0;
    bool chirpedThisFault_ = false;
    bool troubleHushed_ = false;
    bool troubleAudible_ = false;
    uint32_t troubleHushedAtMs_ = 0;

    AlarmState co_ = AlarmState(Gas::CO);
    AlarmState co2_ = AlarmState(Gas::CO2);
    SeverityLevel coLevel_ = SeverityLevel::NORMAL;
    SeverityLevel co2Level_ = SeverityLevel::NORMAL;

    bool audioActive_ = false;
    bool audioKnown_ = true; // false -> AudioTask's actual state may differ; re-emit
    Gas activeAudioGas_ = Gas::CO;

    void updateGas(AlarmState& state, SeverityLevel& storedLevel, float ppm, Gas gas,
                   uint32_t nowMs, std::vector<AudioCommand>& outCommands);
    void tickWithoutReading(AlarmState& state, uint32_t nowMs);
    void updateTrouble(const GasReading& coReading, uint32_t nowMs,
                       std::vector<AudioCommand>& outCommands);
    void arbitrateAudioPriority(std::vector<AudioCommand>& outCommands); // FR-004a
};

#endif
