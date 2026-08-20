#ifndef CO2_SENSOR_H
#define CO2_SENSOR_H

#include "DataObjects/GasReading.h"

// MH-Z19-family sensor over hardware UART (Serial2). See research.md §3 for
// library choice and §5 for the pin plan (RX=16, TX=17 — both free on this
// board; not shared with the I2C bus at 32/25 or the display SPI bus).
void setupCO2Sensor();

// Reads the sensor and returns a GasReading{gas=CO2}. Reports
// SensorStatus::WARMING_UP for the first 3 minutes after setupCO2Sensor()
// (FR-011, clarified) and SensorStatus::FAULT if the sensor doesn't respond
// or reports its own error code (FR-010). Before the very first successful
// read, status is FAULT (FR-016a — see GasReading's default).
GasReading readCO2Sensor();

#endif
