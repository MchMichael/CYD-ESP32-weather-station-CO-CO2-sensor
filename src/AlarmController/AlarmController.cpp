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
// Exception: CO2 Elevated -> Normal falls at 500 ppm, not 760. Once CO2 has
// risen to 800+, ventilation counts as finished (and the "all clear" plays)
// only when the room is actually back near outdoor air, not just under 800.
constexpr Thresholds kCoThresholds{9.0f, 8.55f, 25.0f, 23.75f};
constexpr Thresholds kCo2Thresholds{800.0f, 600.0f, 1500.0f, 1425.0f};

// classify() only works if the four values are strictly ordered like this.
// E.g. a fallElevated above riseDanger makes DANGER drop straight back to
// NORMAL on the next tick and re-trigger on the one after — an endless
// restart of the spoken notification + tone.
constexpr bool thresholdsOrdered(const Thresholds& t) {
    return t.fallElevated < t.riseElevated && t.riseElevated < t.fallDanger &&
           t.fallDanger < t.riseDanger;
}
static_assert(thresholdsOrdered(kCoThresholds),
              "CO thresholds must satisfy fallElevated < riseElevated < fallDanger < riseDanger");
static_assert(thresholdsOrdered(kCo2Thresholds),
              "CO2 thresholds must satisfy fallElevated < riseElevated < fallDanger < riseDanger");

Thresholds thresholdsFor(Gas gas) {
    return gas == Gas::CO ? kCoThresholds : kCo2Thresholds;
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

float AlarmController::Median3Filter::push(float ppm) {
    samples[next] = ppm;
    next = (next + 1) % 3;
    if (count < 3) {
        ++count;
    }
    if (count < 3) {
        return ppm;
    }
    const float a = samples[0], b = samples[1], c = samples[2];
    if ((a <= b && b <= c) || (c <= b && b <= a)) return b;
    if ((b <= a && a <= c) || (c <= a && a <= b)) return a;
    return c;
}

void AlarmController::update(const GasReading& coReading, const GasReading& co2Reading,
                              uint32_t nowMs, std::vector<AudioCommand>& outCommands) {
    if (coReading.status == SensorStatus::OK) {
        updateGas(co_, coLevel_, coFilter_.push(coReading.ppm), Gas::CO, nowMs, outCommands);
    } else {
        coFilter_.reset();
        tickWithoutReading(co_, nowMs);
    }
    if (co2Reading.status == SensorStatus::OK) {
        updateGas(co2_, co2Level_, co2Filter_.push(co2Reading.ppm), Gas::CO2, nowMs, outCommands);
    } else {
        co2Filter_.reset();
        tickWithoutReading(co2_, nowMs);
    }
    arbitrateAudioPriority(outCommands);
    updateTrouble(coReading, nowMs, outCommands);
}

void AlarmController::tickWithoutReading(AlarmState& state, uint32_t nowMs) {
    // SOUNDING stays SOUNDING (no reading to clear it); INACTIVE stays
    // INACTIVE. Only the silence timer must keep running — otherwise a
    // sensor dropping out after silencing would mute the alarm forever.
    if (state.phase == AlarmPhase::SILENCED_PENDING &&
        nowMs - state.silencedAtMs >= kReAlertDelayMs) {
        state.phase = AlarmPhase::SOUNDING;
    }
}

void AlarmController::updateTrouble(const GasReading& coReading, uint32_t nowMs,
                                    std::vector<AudioCommand>& outCommands) {
    troubleAudible_ = false;
    if (coReading.status != SensorStatus::FAULT) {
        coFaulted_ = false;
        troubleHushed_ = false; // a new fault later starts un-hushed
        return;
    }
    if (!coFaulted_) {
        coFaulted_ = true;
        coFaultSinceMs_ = nowMs;
        chirpedThisFault_ = false;
    }
    if (troubleHushed_ && nowMs - troubleHushedAtMs_ >= kTroubleHushMs) {
        troubleHushed_ = false;
    }
    if (troubleHushed_ || nowMs - coFaultSinceMs_ < kTroubleGraceMs) {
        return;
    }
    troubleAudible_ = true;
    if (co_.phase == AlarmPhase::SOUNDING || co2_.phase == AlarmPhase::SOUNDING) {
        return; // the alarm tone is already louder than any chirp
    }
    if (!chirpedThisFault_ || nowMs - lastChirpMs_ >= kChirpIntervalMs) {
        outCommands.push_back(AudioCommand{AudioCommandType::CHIRP, Gas::CO, SeverityLevel::NORMAL});
        lastChirpMs_ = nowMs;
        chirpedThisFault_ = true;
    }
}

void AlarmController::updateGas(AlarmState& state, SeverityLevel& storedLevel,
                                 float ppm, Gas gas, uint32_t nowMs,
                                 std::vector<AudioCommand>& outCommands) {
    const SeverityLevel newLevel = classify(gas, ppm, storedLevel);

    // FR-006/006a/006b: spoken notification on level transitions.
    if (newLevel > storedLevel) {
        // Rising transition (Normal->Elevated, Elevated->Danger, or a direct
        // Normal->Danger jump): announced for both gases.
        outCommands.push_back(AudioCommand{AudioCommandType::PLAY_NOTIFICATION, gas, newLevel});
    } else if (newLevel < storedLevel) {
        // Falling transition: only CO2 recovering all the way to Normal gets
        // a spoken "all clear" (FR-006b); CO never announces recovery (FR-006a).
        if (gas == Gas::CO2 && newLevel == SeverityLevel::NORMAL) {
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

    if (troubleAudible_) {
        troubleHushed_ = true; // a press also hushes CO trouble chirps for 1 h
        troubleHushedAtMs_ = nowMs;
    }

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
        if (!audioKnown_ || !audioActive_ || activeAudioGas_ != desired) {
            outCommands.push_back(AudioCommand{AudioCommandType::PLAY_TONE, desired, SeverityLevel::NORMAL});
            audioActive_ = true;
            activeAudioGas_ = desired;
        }
    } else if (!audioKnown_ || audioActive_) {
        outCommands.push_back(AudioCommand{AudioCommandType::STOP_TONE, activeAudioGas_, SeverityLevel::NORMAL});
        audioActive_ = false;
    }
    audioKnown_ = true;
}
