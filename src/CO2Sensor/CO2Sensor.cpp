#include "CO2Sensor/CO2Sensor.h"
#include <Arduino.h>
#include <MHZ19.h>

namespace {
// GPIO16/17 are free but this Sunton 3.5" board doesn't break them out to any
// connector — they're only reachable via the onboard RGB status LED's
// blue/green legs (GPIO16=blue, GPIO17=green, confirmed by blink test), which
// aren't used elsewhere in this project. MH-Z19 RX/TX are soldered there
// instead of to any JST header.
constexpr int kRxPin = 16;
constexpr int kTxPin = 17;
constexpr uint32_t kWarmupMs = 3UL * 60UL * 1000UL; // FR-011, clarified: 3 minutes

HardwareSerial co2Serial(2);
MHZ19 mhz19;
uint32_t warmupStartedAtMs = 0;
} // namespace

void setupCO2Sensor() {
    co2Serial.begin(9600, SERIAL_8N1, kRxPin, kTxPin);
    mhz19.begin(co2Serial);
    mhz19.autoCalibration(false); // fixed thresholds (FR-002) call for stable, uncalibrated readings
    warmupStartedAtMs = millis();
}

GasReading readCO2Sensor() {
    GasReading reading;
    reading.gas = Gas::CO2;
    reading.timestampMs = millis();

    if (reading.timestampMs - warmupStartedAtMs < kWarmupMs) {
        reading.status = SensorStatus::WARMING_UP;
        return reading;
    }

    const int ppm = mhz19.getCO2();
    if (mhz19.errorCode != RESULT_OK || ppm <= 0) {
        reading.status = SensorStatus::FAULT;
        return reading;
    }

    reading.status = SensorStatus::OK;
    reading.ppm = static_cast<float>(ppm);
    return reading;
}
