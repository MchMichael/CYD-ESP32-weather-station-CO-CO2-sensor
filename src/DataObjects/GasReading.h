#ifndef GAS_READING_H
#define GAS_READING_H

#include <cstdint>

// Kept free of <Arduino.h> so AlarmController and this header can be
// unit-tested under the PlatformIO `native` environment (see platformio.ini).

enum class Gas { CO, CO2 };

// Per FR-002. Sensor-fault and warm-up are tracked separately via SensorStatus,
// not as a fourth severity tier, so they can't be confused with a real reading.
enum class SeverityLevel { NORMAL, ELEVATED, DANGER };

// Captures the edge cases in FR-010/FR-011 without overloading SeverityLevel.
enum class SensorStatus { OK, FAULT, WARMING_UP };

struct GasReading {
    Gas gas;
    float ppm = 0.0f;                       // meaningless if status != OK
    SensorStatus status = SensorStatus::FAULT; // FR-016a: default to FAULT until first valid read
    SeverityLevel level = SeverityLevel::NORMAL; // valid only when status == OK
    uint32_t timestampMs = 0;               // millis() at sample time
};

#endif
