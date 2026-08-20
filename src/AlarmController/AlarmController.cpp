#include "AlarmController/AlarmController.h"

namespace {

struct Thresholds {
    float riseElevated;
    float fallElevated;
    float riseDanger;
    float fallDanger;
};

// Concrete hysteresis values from data-model.md: each falling threshold is
// 5% below its rising threshold, matching SC-004's "within 5% of a boundary"
// band so a reading oscillating inside it cannot re-trigger more than once/minute.
Thresholds thresholdsFor(Gas gas) {
    if (gas == Gas::CO) {
        return Thresholds{9.0f, 8.55f, 25.0f, 23.75f};
    }
    return Thresholds{800.0f, 760.0f, 1500.0f, 1425.0f}; // CO2
}

} // namespace

AlarmController::AlarmController() = default;

SeverityLevel AlarmController::classify(Gas gas, float ppm, SeverityLevel currentLevel) {
    const Thresholds t = thresholdsFor(gas);

    switch (currentLevel) {
        case SeverityLevel::NORMAL:
            if (ppm >= t.riseDanger) return SeverityLevel::DANGER;
            if (ppm >= t.riseElevated) return SeverityLevel::ELEVATED;
            return SeverityLevel::NORMAL;

        case SeverityLevel::ELEVATED:
            if (ppm >= t.riseDanger) return SeverityLevel::DANGER;
            if (ppm < t.fallElevated) return SeverityLevel::NORMAL;
            return SeverityLevel::ELEVATED;

        case SeverityLevel::DANGER:
            if (ppm < t.fallElevated) return SeverityLevel::NORMAL;
            if (ppm < t.fallDanger) return SeverityLevel::ELEVATED;
            return SeverityLevel::DANGER;
    }
    return currentLevel; // unreachable
}

void AlarmController::update(const GasReading& coReading, const GasReading& co2Reading,
                              uint32_t nowMs, std::vector<AudioCommand>& outCommands) {
    if (coReading.status == SensorStatus::OK) {
        updateGas(co_, coLevel_, coReading, nowMs, outCommands);
    }
    if (co2Reading.status == SensorStatus::OK) {
        updateGas(co2_, co2Level_, co2Reading, nowMs, outCommands);
    }
    arbitrateAudioPriority(outCommands);
}

void AlarmController::updateGas(AlarmState& state, SeverityLevel& storedLevel,
                                 const GasReading& reading, uint32_t nowMs,
                                 std::vector<AudioCommand>& outCommands) {
    const SeverityLevel newLevel = classify(reading.gas, reading.ppm, storedLevel);

    // FR-006/006a/006b: spoken notification on level transitions.
    if (newLevel > storedLevel) {
        // Rising transition (Normal->Elevated, Elevated->Danger, or a direct
        // Normal->Danger jump): announced for both gases.
        outCommands.push_back(AudioCommand{AudioCommandType::PLAY_NOTIFICATION, reading.gas, newLevel});
    } else if (newLevel < storedLevel) {
        // Falling transition: only CO2 recovering all the way to Normal gets
        // a spoken "all clear" (FR-006b); CO never announces recovery (FR-006a).
        if (reading.gas == Gas::CO2 && newLevel == SeverityLevel::NORMAL) {
            outCommands.push_back(AudioCommand{AudioCommandType::PLAY_NOTIFICATION, Gas::CO2, SeverityLevel::NORMAL});
        }
    }
    storedLevel = newLevel;

    // FR-003/004/005/007/008: per-gas tone alarm state machine.
    switch (state.phase) {
        case AlarmPhase::INACTIVE:
            if (newLevel == SeverityLevel::DANGER) {
                state.phase = AlarmPhase::SOUNDING;
                state.startedAtMs = nowMs;
            }
            break;

        case AlarmPhase::SOUNDING:
            if (newLevel != SeverityLevel::DANGER) {
                state.phase = AlarmPhase::INACTIVE;
            }
            break;

        case AlarmPhase::SILENCED_PENDING:
            if (newLevel != SeverityLevel::DANGER) {
                state.phase = AlarmPhase::INACTIVE;
            } else if (newLevel > state.levelWhenSilenced) {
                // FR-008 "worsens beyond the level it was silenced at": with
                // only three severity tiers and silencing only reachable at
                // DANGER (the top tier), this is presently unreachable — kept
                // for spec fidelity in case levelWhenSilenced ever tracks
                // finer-grained (ppm) severity in the future.
                state.phase = AlarmPhase::SOUNDING;
            } else if (nowMs - state.silencedAtMs >= kReAlertDelayMs) {
                state.phase = AlarmPhase::SOUNDING;
            }
            break;
    }
}

void AlarmController::silenceAll(uint32_t nowMs, std::vector<AudioCommand>& outCommands) {
    bool silencedAny = false;

    if (co_.phase == AlarmPhase::SOUNDING) {
        co_.phase = AlarmPhase::SILENCED_PENDING;
        co_.silencedAtMs = nowMs;
        co_.levelWhenSilenced = coLevel_;
        silencedAny = true;
    }
    if (co2_.phase == AlarmPhase::SOUNDING) {
        co2_.phase = AlarmPhase::SILENCED_PENDING;
        co2_.silencedAtMs = nowMs;
        co2_.levelWhenSilenced = co2Level_;
        silencedAny = true;
    }

    if (silencedAny) {
        outCommands.push_back(AudioCommand{AudioCommandType::SILENCE_ALL, Gas::CO, SeverityLevel::NORMAL});
        audioActive_ = false;
    }
}

void AlarmController::arbitrateAudioPriority(std::vector<AudioCommand>& outCommands) {
    const bool coAudible = (co_.phase == AlarmPhase::SOUNDING);
    const bool co2Audible = (co2_.phase == AlarmPhase::SOUNDING);

    bool desiredAny = false;
    Gas desired = Gas::CO;
    if (coAudible) {
        desired = Gas::CO; // FR-004a: CO always wins when both are SOUNDING
        desiredAny = true;
    } else if (co2Audible) {
        desired = Gas::CO2;
        desiredAny = true;
    }

    if (desiredAny) {
        if (!audioActive_ || activeAudioGas_ != desired) {
            outCommands.push_back(AudioCommand{AudioCommandType::PLAY_TONE, desired, SeverityLevel::NORMAL});
            audioActive_ = true;
            activeAudioGas_ = desired;
        }
    } else if (audioActive_) {
        outCommands.push_back(AudioCommand{AudioCommandType::STOP_TONE, activeAudioGas_, SeverityLevel::NORMAL});
        audioActive_ = false;
    }
}
