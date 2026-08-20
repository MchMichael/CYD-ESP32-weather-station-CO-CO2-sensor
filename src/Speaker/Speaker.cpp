#include "Speaker/Speaker.h"
#include <Arduino.h>
#include <math.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <AudioOutputI2S.h>
#include <AudioFileSourceSD.h>
#include <AudioGeneratorMP3.h>
#include <SD.h>
#include <SPI.h>
#include "DataObjects/Queues.h"
#include "DataObjects/AlarmTypes.h"
#include "DataObjects/AudioNotification.h"

namespace {
// I2S pins (tone + MP3 share this single output path, research.md §5) and
// the SD card's own VSPI bus, kept separate from the display's HSPI bus
// (display.hpp) and the I2C/UART pins used by the other sensors — see the
// full pin map in main.cpp.
constexpr int kI2sBclkPin = 26;
constexpr int kI2sLrcPin = 22;
constexpr int kI2sDoutPin = 21;
constexpr int kSdCsPin = 4;
constexpr int kSdSckPin = 18;
constexpr int kSdMisoPin = 19;
constexpr int kSdMosiPin = 23;

constexpr int kSampleRateHz = 44100;
constexpr float kCo2ToneHz = 3000.0f; // loud, high-frequency (FR-003)
constexpr float kCoToneHz = 1200.0f;  // distinguishable from the CO2 tone (FR-004)

AudioOutputI2S* audioOut = nullptr;
SPIClass sdSpi(VSPI);
bool sdAvailable = false;

bool toneActive = false;
Gas toneGas = Gas::CO;
double tonePhase = 0.0;

AudioFileSourceSD* notificationSource = nullptr;
AudioGeneratorMP3* notificationDecoder = nullptr;

void stopNotification() {
    if (notificationDecoder) {
        if (notificationDecoder->isRunning()) {
            notificationDecoder->stop();
        }
        delete notificationDecoder;
        notificationDecoder = nullptr;
    }
    if (notificationSource) {
        delete notificationSource;
        notificationSource = nullptr;
    }
}

void startTone(Gas gas) {
    // FR-004a: the tone and a spoken notification are mutually exclusive on
    // the one shared speaker; an explicitly-commanded tone always wins.
    stopNotification();
    toneActive = true;
    toneGas = gas;
    tonePhase = 0.0;
}

void stopTone() {
    toneActive = false;
}

void writeToneSample() {
    const float freq = (toneGas == Gas::CO2) ? kCo2ToneHz : kCoToneHz;
    const double increment = 2.0 * PI * freq / kSampleRateHz;
    const int16_t sample = static_cast<int16_t>(sinf(static_cast<float>(tonePhase)) * 22000.0f);
    int16_t stereo[2] = {sample, sample};
    audioOut->ConsumeSample(stereo);
    tonePhase += increment;
    if (tonePhase > 2.0 * PI) {
        tonePhase -= 2.0 * PI;
    }
}

void startNotification(Gas gas, SeverityLevel level) {
    if (!sdAvailable) {
        return; // FR-013: no SD card -> silently skip, tone alarm unaffected
    }
    const char* path = audioNotificationPath(gas, level);
    if (!path) {
        return; // e.g. CO recovering to Normal (FR-006a) has no file by design
    }

    // A notification takes the speaker over an in-progress notification, but
    // deliberately does NOT touch `toneActive` — if a tone alarm is still
    // wanted, it resumes automatically once this notification finishes,
    // since the task loop below always re-checks `toneActive` afterward.
    stopNotification();

    notificationSource = new AudioFileSourceSD(path);
    if (!notificationSource->isOpen()) {
        delete notificationSource;
        notificationSource = nullptr;
        return; // FR-013: missing file -> silently skip
    }
    notificationDecoder = new AudioGeneratorMP3();
    notificationDecoder->begin(notificationSource, audioOut);
}

} // namespace

void audioTaskFunction(void*) {
    audioOut = new AudioOutputI2S();
    audioOut->SetPinout(kI2sBclkPin, kI2sLrcPin, kI2sDoutPin);
    audioOut->SetRate(kSampleRateHz);
    audioOut->SetGain(1.0f);

    sdSpi.begin(kSdSckPin, kSdMisoPin, kSdMosiPin, kSdCsPin);
    sdAvailable = SD.begin(kSdCsPin, sdSpi); // FR-013: missing/unreadable card degrades gracefully

    AudioCommand cmd;
    for (;;) {
        if (xQueueReceive(audioCommandQueue, &cmd, pdMS_TO_TICKS(20)) == pdTRUE) {
            switch (cmd.type) {
                case AudioCommandType::PLAY_TONE:
                    startTone(cmd.gas);
                    break;
                case AudioCommandType::STOP_TONE:
                    stopTone();
                    break;
                case AudioCommandType::PLAY_NOTIFICATION:
                    startNotification(cmd.gas, cmd.level);
                    break;
                case AudioCommandType::SILENCE_ALL:
                    // "Silence" means quiet now — stop both the tone and any
                    // in-progress spoken notification (FR-007).
                    stopTone();
                    stopNotification();
                    break;
            }
        }

        if (notificationDecoder && notificationDecoder->isRunning()) {
            if (!notificationDecoder->loop()) {
                stopNotification(); // finished or errored; tone (if wanted) resumes next iteration
            }
        } else if (toneActive) {
            writeToneSample();
        }
    }
}
