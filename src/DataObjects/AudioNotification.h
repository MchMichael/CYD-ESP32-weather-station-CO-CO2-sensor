#ifndef AUDIO_NOTIFICATION_H
#define AUDIO_NOTIFICATION_H

#include "DataObjects/GasReading.h"

// Static (gas, level) -> SD file path mapping (FR-006, FR-006a, FR-006b).
// CO has entries only for rising transitions (ELEVATED/DANGER); CO2 also has
// a NORMAL entry, used only for its "all clear" recovery notification —
// there is deliberately no CO NORMAL entry (FR-006a: CO never announces
// recovery). Files are provisioned in advance on the SD card (spec.md
// Assumptions); a missing card or missing file degrades to tone-only (FR-013)
// — see Speaker.cpp's caller, which no-ops on a null/unopenable path rather
// than failing.
inline const char* audioNotificationPath(Gas gas, SeverityLevel level) {
    if (gas == Gas::CO) {
        switch (level) {
            case SeverityLevel::ELEVATED: return "/audio/co_elevated.mp3";
            case SeverityLevel::DANGER:   return "/audio/co_danger.mp3";
            default: return nullptr; // no CO NORMAL entry (FR-006a)
        }
    }
    // Gas::CO2
    switch (level) {
        case SeverityLevel::ELEVATED: return "/audio/co2_elevated.mp3";
        case SeverityLevel::DANGER:   return "/audio/co2_danger.mp3";
        case SeverityLevel::NORMAL:   return "/audio/co2_all_clear.mp3"; // FR-006b
    }
    return nullptr;
}

#endif
