#include "COSensor/COSensor.h"
#include <Arduino.h>
#include <HardwareSerial.h>

namespace {
// GPIO35 is input-only and has NO internal pull-up: an external 10k pull-up
// to 3.3V is required so a disconnected sensor reads as a quiet idle line
// (-> clean FAULT) instead of a floating pin generating random bytes.
constexpr int kRxPin = 35;
constexpr uint32_t kFaultTimeoutMs = 5000; // no valid frame in 5s -> FAULT (sensor sends ~1/s)
constexpr size_t kFrameLen = 9;

// Hardware UART1 routed to GPIO35 through the GPIO matrix (input-only pins
// are fine as UART RX). Unlike software serial, reception doesn't depend on
// GPIO-interrupt timing, so display/WiFi/flash activity can't corrupt bits.
// UART0 = USB console, UART2 = MH-Z19 (CO2Sensor.cpp).
HardwareSerial coSerial(1);
float latestPpm = 0.0f;
uint32_t lastValidFrameMs = 0;
bool everReceived = false;

// Winsen ZE07-CO "Initiative Upload" frame (datasheet Table 4):
// [0]=0xFF [1]=gas type (CO=0x04) [2]=unit (ppm=0x03) [3]=decimal places
// [4..5]=concentration, big-endian, scaled by 10^-decimalPlaces [6..7]=full
// range [8]=checksum.
bool tryParseFrame(const uint8_t* frame, float& ppmOut) {
    if (frame[0] != 0xFF || frame[1] != 0x04 || frame[2] != 0x03 || frame[3] > 3) {
        return false;
    }
    uint8_t sum = 0;
    for (size_t i = 1; i <= 7; ++i) {
        sum += frame[i];
    }
    const uint8_t checksum = static_cast<uint8_t>(0xFF - sum + 1);
    if (checksum != frame[8]) {
        return false;
    }
    const uint16_t raw = static_cast<uint16_t>((frame[4] << 8) | frame[5]);
    const uint16_t fullRange = static_cast<uint16_t>((frame[6] << 8) | frame[7]);
    if (fullRange != 0 && raw > fullRange) {
        return false; // physically implausible for this sensor
    }
    float scale = 1.0f;
    for (uint8_t d = 0; d < frame[3]; ++d) {
        scale *= 10.0f;
    }
    ppmOut = static_cast<float>(raw) / scale;
    return true;
}

// Sliding window over the byte stream: on a bad candidate frame we drop
// only its first byte and retry from the next one, so a 0xFF inside a
// frame's data can't cost us the following (real) frame.
uint8_t window[kFrameLen];
size_t windowLen = 0;
} // namespace

void setupCOSensor() {
    // RX-only (txPin = -1): the sensor's default Initiative Upload mode
    // needs no commands from the host.
    coSerial.begin(9600, SERIAL_8N1, kRxPin, -1);
}

GasReading readCOSensor() {
    while (coSerial.available() > 0) {
        const int b = coSerial.read();
        if (windowLen == 0 && b != 0xFF) {
            continue; // waiting for a start byte
        }
        window[windowLen++] = static_cast<uint8_t>(b);
        if (windowLen < kFrameLen) {
            continue;
        }

        float ppm;
        if (tryParseFrame(window, ppm)) {
            latestPpm = ppm;
            lastValidFrameMs = millis();
            everReceived = true;
            windowLen = 0;
            continue;
        }

        // Bad frame: shift left to the next 0xFF candidate (if any).
        size_t next = 1;
        while (next < kFrameLen && window[next] != 0xFF) {
            ++next;
        }
        windowLen = kFrameLen - next;
        memmove(window, window + next, windowLen);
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
