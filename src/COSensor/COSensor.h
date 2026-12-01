#ifndef CO_SENSOR_H
#define CO_SENSOR_H

#include "DataObjects/GasReading.h"

// ZE07-CO sensor, read RX-only on GPIO35 (an ESP32 input-only pin) via
// hardware UART1 (GPIO matrix), in the sensor's default Initiative Upload
// mode so no TX line to the sensor is needed. GPIO35 needs an external
// 10k pull-up to 3.3V (no internal pull-ups on GPIO34-39).
void setupCOSensor();

// Reads the latest ZE07-CO frame and returns a GasReading{gas=CO}.
// SensorStatus::FAULT is reported if no valid frame has arrived recently
// (disconnected/faulty sensor, FR-010) or before the first successful read
// (FR-016a — see GasReading's default).
GasReading readCOSensor();

#endif
