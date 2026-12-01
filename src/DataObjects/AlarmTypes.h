#ifndef ALARM_TYPES_H
#define ALARM_TYPES_H

#include <cstdint>
#include "DataObjects/GasReading.h"

// AlarmState and AudioCommand are the two structs declared here. There is no
// separate "AlarmEvent" type (see data-model.md's note on this).

enum class AlarmPhase { INACTIVE, SOUNDING, SILENCED_PENDING };

// One instance per Gas, owned exclusively by AlarmController. Explicit
// constructor (rather than relying on aggregate-init with default member
// initializers) since the ESP32 toolchain's older compiler doesn't reliably
// support that C++14/17 aggregate form.
struct AlarmState {
    Gas gas;
    AlarmPhase phase;
    uint32_t startedAtMs;                    // when this alarm instance first began sounding
    uint32_t silencedAtMs;                   // valid only when phase == SILENCED_PENDING
    SeverityLevel levelWhenSilenced;         // valid only when phase == SILENCED_PENDING

    explicit AlarmState(Gas g = Gas::CO)
        : gas(g), phase(AlarmPhase::INACTIVE), startedAtMs(0), silencedAtMs(0),
          levelWhenSilenced(SeverityLevel::NORMAL) {}
};

// CHIRP: one short "trouble" beep (sensor fault), never interrupts an
// alarm tone or a spoken notification.
enum class AudioCommandType { PLAY_TONE, STOP_TONE, PLAY_NOTIFICATION, SILENCE_ALL, CHIRP };

// Queue message, MainTask (core 1) -> AudioTask (core 0). AudioTask has no
// alarm business logic of its own; it only executes these commands.
struct AudioCommand {
    AudioCommandType type;
    Gas gas;                    // meaningful for PLAY_TONE / PLAY_NOTIFICATION
    SeverityLevel level;        // meaningful for PLAY_NOTIFICATION only

    AudioCommand() : type(AudioCommandType::STOP_TONE), gas(Gas::CO), level(SeverityLevel::NORMAL) {}
    AudioCommand(AudioCommandType t, Gas g, SeverityLevel l = SeverityLevel::NORMAL)
        : type(t), gas(g), level(l) {}
};

#endif
