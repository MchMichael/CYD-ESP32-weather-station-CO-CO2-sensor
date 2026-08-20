#include "COSensor/COSensor.h"
#include <Arduino.h>
#include <SoftwareSerial.h>

namespace {
constexpr int kRxPin = 35;                 // input-only pin; RX only (research.md §4)
constexpr uint32_t kFaultTimeoutMs = 5000; // no valid frame in 5s -> FAULT (sensor sends ~1/s)

EspSoftwareSerial::UART coSerial;
float latestPpm = 0.0f;
uint32_t lastValidFrameMs = 0;
bool everReceived = false;

// Winsen "Initiative Upload" frame shared across the ZE0x family:
// [0]=0xFF [1]=0x86 [2..3]=ppm (big-endian) [4..7]=reserved [8]=checksum
bool tryParseFrame(uint8_t* frame, float& ppmOut) {
    if (frame[0] != 0xFF || frame[1] != 0x86) {
        return false;
    }
    uint8_t sum = 0;
    for (int i = 1; i <= 7; ++i) {
        sum += frame[i];
    }
    const uint8_t checksum = static_cast<uint8_t>(0xFF - sum + 1);
    if (checksum != frame[8]) {
        return false;
    }
    ppmOut = static_cast<float>((frame[2] << 8) | frame[3]);
    return true;
}
} // namespace

void setupCOSensor() {
    // RX-only: txPin = -1, matching the Initiative Upload mode decision.
    coSerial.begin(9600, EspSoftwareSerial::SWSERIAL_8N1, kRxPin, -1, false);
}

GasReading readCOSensor() {
    // Drain the buffer looking for a synced, checksum-valid 9-byte frame.
    while (coSerial.available() >= 9) {
        if (coSerial.peek() != 0xFF) {
            coSerial.read(); // resync: discard until we see a start byte
            continue;
        }
        uint8_t frame[9];
        size_t n = coSerial.readBytes(frame, 9);
        if (n == 9) {
            float ppm;
            if (tryParseFrame(frame, ppm)) {
                latestPpm = ppm;
                lastValidFrameMs = millis();
                everReceived = true;
            }
        }
    }

    GasReading reading;
    reading.gas = Gas::CO;
    reading.timestampMs = millis();

    if (!everReceived || (reading.timestampMs - lastValidFrameMs > kFaultTimeoutMs)) {
        reading.status = SensorStatus::FAULT;
        return reading;
    }

    reading.status = SensorStatus::OK;
    reading.ppm = latestPpm;
    return reading;
}
