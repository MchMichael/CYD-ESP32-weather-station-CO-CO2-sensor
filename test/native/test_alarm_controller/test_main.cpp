#include <unity.h>
#include <vector>
#include "AlarmController/AlarmController.h"

// The `native` env (platformio.ini) has no test_build_src, and pulling in
// all of src/ would fail anyway (main.cpp etc. are Arduino-only). Instead
// pull the implementation in directly: AlarmController.cpp/.h and their
// DataObjects/ dependencies are deliberately framework-free (no Arduino.h,
// no FreeRTOS, no millis()) so this compiles cleanly under plain `native`
// (research.md §6 — this is the one piece with no hardware dependency).
#include "../../../src/AlarmController/AlarmController.cpp"

namespace {

constexpr uint32_t kFiveMinutesMs = 5UL * 60UL * 1000UL;

GasReading makeReading(Gas gas, float ppm, SensorStatus status = SensorStatus::OK, uint32_t t = 0) {
    GasReading r;
    r.gas = gas;
    r.ppm = ppm;
    r.status = status;
    r.timestampMs = t;
    return r;
}

bool hasCommand(const std::vector<AudioCommand>& commands, AudioCommandType type, Gas gas) {
    for (const auto& c : commands) {
        if (c.type == type && c.gas == gas) return true;
    }
    return false;
}

} // namespace

void setUp(void) {}
void tearDown(void) {}

// --- FR-002 classification ---

void test_classify_co_normal_to_elevated_to_danger(void) {
    TEST_ASSERT_TRUE(AlarmController::classify(Gas::CO, 5.0f, SeverityLevel::NORMAL) == SeverityLevel::NORMAL);
    TEST_ASSERT_TRUE(AlarmController::classify(Gas::CO, 9.0f, SeverityLevel::NORMAL) == SeverityLevel::ELEVATED);
    TEST_ASSERT_TRUE(AlarmController::classify(Gas::CO, 25.0f, SeverityLevel::ELEVATED) == SeverityLevel::DANGER);
}

void test_classify_co2_direct_normal_to_danger_spike(void) {
    TEST_ASSERT_TRUE(AlarmController::classify(Gas::CO2, 2000.0f, SeverityLevel::NORMAL) == SeverityLevel::DANGER);
}

// --- FR-012 hysteresis / SC-004 (<=1 re-trigger/minute within 5% of a boundary) ---

void test_hysteresis_holds_within_5_percent_band_does_not_flip(void) {
    // CO Danger's falling threshold is 23.75 ppm (data-model.md); a reading
    // sitting at 24 ppm is within the 5% band and must stay DANGER across
    // repeated ticks, not flip back and forth (satisfies SC-004's <=1/minute).
    SeverityLevel level = SeverityLevel::DANGER;
    for (int i = 0; i < 10; ++i) {
        level = AlarmController::classify(Gas::CO, 24.0f, level);
        TEST_ASSERT_TRUE(level == SeverityLevel::DANGER);
    }
}

void test_hysteresis_drops_only_below_falling_threshold(void) {
    const SeverityLevel level = AlarmController::classify(Gas::CO, 23.0f, SeverityLevel::DANGER); // < 23.75 fallDanger
    TEST_ASSERT_TRUE(level == SeverityLevel::ELEVATED);
}

// --- FR-004a CO/CO2 audio priority arbitration ---

void test_co_wins_audio_priority_when_both_danger(void) {
    AlarmController controller;
    std::vector<AudioCommand> commands;
    controller.update(makeReading(Gas::CO, 30.0f), makeReading(Gas::CO2, 2000.0f), 1000, commands);

    TEST_ASSERT_TRUE(hasCommand(commands, AudioCommandType::PLAY_TONE, Gas::CO));
    TEST_ASSERT_FALSE(hasCommand(commands, AudioCommandType::PLAY_TONE, Gas::CO2));
    TEST_ASSERT_TRUE(controller.state(Gas::CO).phase == AlarmPhase::SOUNDING);
    TEST_ASSERT_TRUE(controller.state(Gas::CO2).phase == AlarmPhase::SOUNDING);
}

void test_co2_takes_over_speaker_when_co_clears(void) {
    AlarmController controller;
    std::vector<AudioCommand> commands;
    controller.update(makeReading(Gas::CO, 30.0f), makeReading(Gas::CO2, 2000.0f), 1000, commands);
    commands.clear();

    controller.update(makeReading(Gas::CO, 2.0f), makeReading(Gas::CO2, 2000.0f), 2000, commands);

    TEST_ASSERT_TRUE(hasCommand(commands, AudioCommandType::PLAY_TONE, Gas::CO2));
}

// --- FR-006/006a/006b notifications ---

void test_co_recovery_to_normal_has_no_notification(void) {
    AlarmController controller;
    std::vector<AudioCommand> commands;
    controller.update(makeReading(Gas::CO, 30.0f), makeReading(Gas::CO2, 100.0f), 1000, commands); // rises -> notif
    commands.clear();

    controller.update(makeReading(Gas::CO, 2.0f), makeReading(Gas::CO2, 100.0f), 2000, commands); // falls to Normal

    TEST_ASSERT_FALSE(hasCommand(commands, AudioCommandType::PLAY_NOTIFICATION, Gas::CO));
}

void test_co2_recovery_to_normal_plays_all_clear(void) {
    AlarmController controller;
    std::vector<AudioCommand> commands;
    controller.update(makeReading(Gas::CO, 2.0f), makeReading(Gas::CO2, 2000.0f), 1000, commands);
    commands.clear();

    controller.update(makeReading(Gas::CO, 2.0f), makeReading(Gas::CO2, 100.0f), 2000, commands);

    bool sawAllClear = false;
    for (const auto& c : commands) {
        if (c.type == AudioCommandType::PLAY_NOTIFICATION && c.gas == Gas::CO2 && c.level == SeverityLevel::NORMAL) {
            sawAllClear = true;
        }
    }
    TEST_ASSERT_TRUE(sawAllClear);
}

// Ventilation rule: after rising to Elevated/Danger, CO2 stays Elevated until
// it drops below 500 ppm; the all-clear plays only then.
void test_co2_stays_elevated_until_below_500(void) {
    TEST_ASSERT_TRUE(AlarmController::classify(Gas::CO2, 600.0f, SeverityLevel::ELEVATED) == SeverityLevel::ELEVATED);
    TEST_ASSERT_TRUE(AlarmController::classify(Gas::CO2, 600.0f, SeverityLevel::DANGER) == SeverityLevel::ELEVATED);
    TEST_ASSERT_TRUE(AlarmController::classify(Gas::CO2, 499.0f, SeverityLevel::ELEVATED) == SeverityLevel::NORMAL);
    // Rising threshold unchanged: 600 ppm from Normal is still Normal.
    TEST_ASSERT_TRUE(AlarmController::classify(Gas::CO2, 600.0f, SeverityLevel::NORMAL) == SeverityLevel::NORMAL);
}

void test_co2_all_clear_waits_for_500(void) {
    AlarmController controller;
    std::vector<AudioCommand> commands;
    for (uint32_t t = 1000; t <= 3000; t += 1000) {
        controller.update(makeReading(Gas::CO, 2.0f), makeReading(Gas::CO2, 900.0f), t, commands);
    }
    commands.clear();

    for (uint32_t t = 4000; t <= 6000; t += 1000) {
        controller.update(makeReading(Gas::CO, 2.0f), makeReading(Gas::CO2, 600.0f), t, commands);
    }
    TEST_ASSERT_FALSE(hasCommand(commands, AudioCommandType::PLAY_NOTIFICATION, Gas::CO2));
    TEST_ASSERT_TRUE(controller.level(Gas::CO2) == SeverityLevel::ELEVATED);

    for (uint32_t t = 7000; t <= 9000; t += 1000) {
        controller.update(makeReading(Gas::CO, 2.0f), makeReading(Gas::CO2, 450.0f), t, commands);
    }
    TEST_ASSERT_TRUE(hasCommand(commands, AudioCommandType::PLAY_NOTIFICATION, Gas::CO2));
    TEST_ASSERT_TRUE(controller.level(Gas::CO2) == SeverityLevel::NORMAL);
}

// --- FR-007/FR-008 silence-all + independent re-alert ---

void test_silence_all_silences_both_gases_at_once(void) {
    AlarmController controller;
    std::vector<AudioCommand> commands;
    controller.update(makeReading(Gas::CO, 30.0f), makeReading(Gas::CO2, 2000.0f), 1000, commands);
    commands.clear();

    controller.silenceAll(1500, commands);

    TEST_ASSERT_TRUE(controller.state(Gas::CO).phase == AlarmPhase::SILENCED_PENDING);
    TEST_ASSERT_TRUE(controller.state(Gas::CO2).phase == AlarmPhase::SILENCED_PENDING);

    bool sawSilenceAll = false;
    for (const auto& c : commands) {
        if (c.type == AudioCommandType::SILENCE_ALL) sawSilenceAll = true;
    }
    TEST_ASSERT_TRUE(sawSilenceAll);
}

void test_reAlert_resumes_after_five_minutes_if_still_danger(void) {
    AlarmController controller;
    std::vector<AudioCommand> commands;
    controller.update(makeReading(Gas::CO, 30.0f), makeReading(Gas::CO2, 100.0f), 1000, commands);
    commands.clear();
    controller.silenceAll(1000, commands);
    commands.clear();

    controller.update(makeReading(Gas::CO, 30.0f), makeReading(Gas::CO2, 100.0f), 1000 + kFiveMinutesMs - 1, commands);
    TEST_ASSERT_TRUE(controller.state(Gas::CO).phase == AlarmPhase::SILENCED_PENDING);

    controller.update(makeReading(Gas::CO, 30.0f), makeReading(Gas::CO2, 100.0f), 1000 + kFiveMinutesMs, commands);
    TEST_ASSERT_TRUE(controller.state(Gas::CO).phase == AlarmPhase::SOUNDING);
}

void test_reAlert_independent_per_gas(void) {
    AlarmController controller;
    std::vector<AudioCommand> commands;
    controller.update(makeReading(Gas::CO, 30.0f), makeReading(Gas::CO2, 2000.0f), 1000, commands);
    commands.clear();
    controller.silenceAll(1000, commands);
    commands.clear();

    // CO clears entirely; CO2 stays at Danger and must still re-alert on its
    // own timer, independent of CO's outcome.
    controller.update(makeReading(Gas::CO, 2.0f), makeReading(Gas::CO2, 2000.0f), 1000 + kFiveMinutesMs, commands);

    TEST_ASSERT_TRUE(controller.state(Gas::CO).phase == AlarmPhase::INACTIVE);
    TEST_ASSERT_TRUE(controller.state(Gas::CO2).phase == AlarmPhase::SOUNDING);
}

// --- FR-011 warm-up / FR-010 fault: skipped entirely, no false trigger/suppress ---

void test_warming_up_reading_does_not_trigger_alarm(void) {
    AlarmController controller;
    std::vector<AudioCommand> commands;
    controller.update(makeReading(Gas::CO, 2.0f), makeReading(Gas::CO2, 5000.0f, SensorStatus::WARMING_UP), 1000, commands);
    TEST_ASSERT_TRUE(controller.state(Gas::CO2).phase == AlarmPhase::INACTIVE);
}

// A dropped PLAY_TONE (full audioCommandQueue) must be re-sent next tick.
void test_invalidate_audio_state_reemits_tone(void) {
    AlarmController ac;
    std::vector<AudioCommand> cmds;
    ac.update(makeReading(Gas::CO, 30.0f), makeReading(Gas::CO2, 400.0f), 0, cmds);
    TEST_ASSERT_TRUE(hasCommand(cmds, AudioCommandType::PLAY_TONE, Gas::CO));

    cmds.clear();
    ac.update(makeReading(Gas::CO, 30.0f), makeReading(Gas::CO2, 400.0f), 1000, cmds);
    TEST_ASSERT_FALSE(hasCommand(cmds, AudioCommandType::PLAY_TONE, Gas::CO));

    ac.invalidateAudioState();
    cmds.clear();
    ac.update(makeReading(Gas::CO, 30.0f), makeReading(Gas::CO2, 400.0f), 2000, cmds);
    TEST_ASSERT_TRUE(hasCommand(cmds, AudioCommandType::PLAY_TONE, Gas::CO));
}

// --- Spike filter (median of 3) ---

void test_single_spike_does_not_trigger_danger(void) {
    AlarmController ac;
    std::vector<AudioCommand> cmds;
    const GasReading co2 = makeReading(Gas::CO2, 400.0f);
    ac.update(makeReading(Gas::CO, 3.0f), co2, 0, cmds);
    ac.update(makeReading(Gas::CO, 3.0f), co2, 1000, cmds);
    ac.update(makeReading(Gas::CO, 300.0f), co2, 2000, cmds); // one bad sample
    TEST_ASSERT_TRUE(ac.level(Gas::CO) == SeverityLevel::NORMAL);
    TEST_ASSERT_TRUE(ac.state(Gas::CO).phase == AlarmPhase::INACTIVE);
}

void test_sustained_rise_triggers_danger_after_two_samples(void) {
    AlarmController ac;
    std::vector<AudioCommand> cmds;
    const GasReading co2 = makeReading(Gas::CO2, 400.0f);
    ac.update(makeReading(Gas::CO, 3.0f), co2, 0, cmds);
    ac.update(makeReading(Gas::CO, 3.0f), co2, 1000, cmds);
    ac.update(makeReading(Gas::CO, 30.0f), co2, 2000, cmds);
    ac.update(makeReading(Gas::CO, 30.0f), co2, 3000, cmds);
    TEST_ASSERT_TRUE(ac.state(Gas::CO).phase == AlarmPhase::SOUNDING);
}

// --- Sensor fault: time keeps running, trouble chirps ---

void test_fault_after_silence_still_realerts_after_five_minutes(void) {
    AlarmController ac;
    std::vector<AudioCommand> cmds;
    const GasReading co2 = makeReading(Gas::CO2, 400.0f);
    ac.update(makeReading(Gas::CO, 30.0f), co2, 1000, cmds);
    ac.silenceAll(1000, cmds);
    cmds.clear();

    const GasReading fault = makeReading(Gas::CO, 0.0f, SensorStatus::FAULT);
    ac.update(fault, co2, 1000 + kFiveMinutesMs - 1, cmds);
    TEST_ASSERT_TRUE(ac.state(Gas::CO).phase == AlarmPhase::SILENCED_PENDING);
    ac.update(fault, co2, 1000 + kFiveMinutesMs, cmds);
    TEST_ASSERT_TRUE(ac.state(Gas::CO).phase == AlarmPhase::SOUNDING);
    TEST_ASSERT_TRUE(hasCommand(cmds, AudioCommandType::PLAY_TONE, Gas::CO));
}

void test_fault_while_sounding_keeps_sounding(void) {
    AlarmController ac;
    std::vector<AudioCommand> cmds;
    const GasReading co2 = makeReading(Gas::CO2, 400.0f);
    ac.update(makeReading(Gas::CO, 30.0f), co2, 1000, cmds);
    cmds.clear();
    ac.update(makeReading(Gas::CO, 0.0f, SensorStatus::FAULT), co2, 2000, cmds);
    TEST_ASSERT_TRUE(ac.state(Gas::CO).phase == AlarmPhase::SOUNDING);
    TEST_ASSERT_FALSE(hasCommand(cmds, AudioCommandType::STOP_TONE, Gas::CO));
}

void test_co_fault_chirps_after_grace_then_every_30s(void) {
    AlarmController ac;
    std::vector<AudioCommand> cmds;
    const GasReading co2 = makeReading(Gas::CO2, 400.0f);
    const GasReading fault = makeReading(Gas::CO, 0.0f, SensorStatus::FAULT);

    ac.update(fault, co2, 0, cmds);
    ac.update(fault, co2, 59000, cmds);
    TEST_ASSERT_FALSE(hasCommand(cmds, AudioCommandType::CHIRP, Gas::CO)); // boot/grace window

    ac.update(fault, co2, 60000, cmds);
    TEST_ASSERT_TRUE(hasCommand(cmds, AudioCommandType::CHIRP, Gas::CO));

    cmds.clear();
    ac.update(fault, co2, 75000, cmds);
    TEST_ASSERT_FALSE(hasCommand(cmds, AudioCommandType::CHIRP, Gas::CO));
    ac.update(fault, co2, 90000, cmds);
    TEST_ASSERT_TRUE(hasCommand(cmds, AudioCommandType::CHIRP, Gas::CO));
}

void test_silence_hushes_chirps_until_fault_clears(void) {
    AlarmController ac;
    std::vector<AudioCommand> cmds;
    const GasReading co2 = makeReading(Gas::CO2, 400.0f);
    const GasReading fault = makeReading(Gas::CO, 0.0f, SensorStatus::FAULT);

    ac.update(fault, co2, 0, cmds);
    ac.update(fault, co2, 60000, cmds); // grace over: chirping
    ac.silenceAll(61000, cmds);
    cmds.clear();
    ac.update(fault, co2, 120000, cmds);
    TEST_ASSERT_FALSE(hasCommand(cmds, AudioCommandType::CHIRP, Gas::CO));

    // Fault clears, then a new fault starts: not hushed anymore.
    ac.update(makeReading(Gas::CO, 2.0f), co2, 121000, cmds);
    ac.update(fault, co2, 122000, cmds);
    ac.update(fault, co2, 122000 + 60000, cmds);
    TEST_ASSERT_TRUE(hasCommand(cmds, AudioCommandType::CHIRP, Gas::CO));
}

// SILENCE during the fault's grace period (e.g. over a CO2 alarm) must not
// pre-emptively hush chirps that haven't started yet.
void test_silence_during_grace_does_not_hush_trouble(void) {
    AlarmController ac;
    std::vector<AudioCommand> cmds;
    const GasReading co2 = makeReading(Gas::CO2, 2000.0f);
    const GasReading fault = makeReading(Gas::CO, 0.0f, SensorStatus::FAULT);

    ac.update(fault, co2, 0, cmds);
    ac.silenceAll(5000, cmds);
    cmds.clear();
    ac.update(fault, makeReading(Gas::CO2, 400.0f), 60000, cmds);
    TEST_ASSERT_TRUE(hasCommand(cmds, AudioCommandType::CHIRP, Gas::CO));
}

// The SILENCE button is shown from canSilence(); a CO fault's chirps must
// keep it available, otherwise they could never be hushed.
void test_can_silence_tracks_tone_and_trouble_chirps(void) {
    AlarmController ac;
    std::vector<AudioCommand> cmds;
    const GasReading co2 = makeReading(Gas::CO2, 400.0f);
    const GasReading fault = makeReading(Gas::CO, 0.0f, SensorStatus::FAULT);

    ac.update(makeReading(Gas::CO, 2.0f), co2, 0, cmds);
    TEST_ASSERT_FALSE(ac.canSilence());

    ac.update(fault, co2, 1000, cmds);
    TEST_ASSERT_FALSE(ac.canSilence()); // still within the grace period
    ac.update(fault, co2, 1000 + 60000, cmds);
    TEST_ASSERT_TRUE(ac.canSilence());

    ac.silenceAll(62000, cmds);
    ac.update(fault, co2, 62000, cmds);
    TEST_ASSERT_FALSE(ac.canSilence());

    AlarmController danger;
    danger.update(makeReading(Gas::CO, 30.0f), co2, 0, cmds);
    TEST_ASSERT_TRUE(danger.canSilence());
    danger.silenceAll(1000, cmds);
    TEST_ASSERT_FALSE(danger.canSilence());
}

int main(int argc, char** argv) {
    UNITY_BEGIN();
    RUN_TEST(test_classify_co_normal_to_elevated_to_danger);
    RUN_TEST(test_classify_co2_direct_normal_to_danger_spike);
    RUN_TEST(test_hysteresis_holds_within_5_percent_band_does_not_flip);
    RUN_TEST(test_hysteresis_drops_only_below_falling_threshold);
    RUN_TEST(test_co_wins_audio_priority_when_both_danger);
    RUN_TEST(test_co2_takes_over_speaker_when_co_clears);
    RUN_TEST(test_co_recovery_to_normal_has_no_notification);
    RUN_TEST(test_co2_recovery_to_normal_plays_all_clear);
    RUN_TEST(test_silence_all_silences_both_gases_at_once);
    RUN_TEST(test_reAlert_resumes_after_five_minutes_if_still_danger);
    RUN_TEST(test_reAlert_independent_per_gas);
    RUN_TEST(test_warming_up_reading_does_not_trigger_alarm);
    RUN_TEST(test_invalidate_audio_state_reemits_tone);
    RUN_TEST(test_single_spike_does_not_trigger_danger);
    RUN_TEST(test_sustained_rise_triggers_danger_after_two_samples);
    RUN_TEST(test_fault_after_silence_still_realerts_after_five_minutes);
    RUN_TEST(test_fault_while_sounding_keeps_sounding);
    RUN_TEST(test_co_fault_chirps_after_grace_then_every_30s);
    RUN_TEST(test_silence_hushes_chirps_until_fault_clears);
    RUN_TEST(test_co2_stays_elevated_until_below_500);
    RUN_TEST(test_co2_all_clear_waits_for_500);
    RUN_TEST(test_can_silence_tracks_tone_and_trouble_chirps);
    RUN_TEST(test_silence_during_grace_does_not_hush_trouble);
    return UNITY_END();
}
