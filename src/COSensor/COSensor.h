#ifndef CO_SENSOR_H
#define CO_SENSOR_H

#include "DataObjects/GasReading.h"

// ZE07-CO sensor, read RX-only on GPIO35 (an ESP32 input-only pin) via
// software serial, in the sensor's Initiative (Q&A) Upload mode so no TX
// line to the sensor is needed. See research.md §4 for the full wiring
// rationale — GPIO35/39 as specified can't drive a software-serial TX line.
void setupCOSensor();

// Reads the latest ZE07-CO frame and returns a GasReading{gas=CO}.
// SensorStatus::FAULT is reported if no valid frame has arrived recently
// (disconnected/faulty sensor, FR-010) or before the first successful read
// (FR-016a — see GasReading's default).
GasReading readCOSensor();

#endif
