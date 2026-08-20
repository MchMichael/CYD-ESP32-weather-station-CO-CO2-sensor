#include "CO2Sensor/CO2Sensor.h"
#include <Arduino.h>
#include <MHZ19.h>

namespace {
constexpr int kRxPin = 16; // Serial2 default RX — see research.md §5 pin plan
constexpr int kTxPin = 17; // Serial2 default TX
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
