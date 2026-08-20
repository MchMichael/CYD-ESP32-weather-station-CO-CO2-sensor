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
    return UNITY_END();
}
