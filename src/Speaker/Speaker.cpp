#include "Speaker/Speaker.h"
#include <Arduino.h>
#include <math.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <esp_task_wdt.h>
#include <driver/i2s.h>
#include <driver/dac.h>
#include <driver/rtc_io.h>
#include <AudioOutputI2S.h>
#include <AudioFileSourceSD.h>
#include <AudioGeneratorMP3.h>
#include <SD.h>
#include <SPI.h>
#include "DataObjects/Queues.h"
#include "DataObjects/AlarmTypes.h"
#include "DataObjects/AudioNotification.h"

namespace {
// Audio goes out through the ESP32's built-in DAC2 on GPIO26, which on this
// Sunton board feeds the onboard amplifier -> "SPEAKER" connector. It is NOT
// a digital I2S bus (no external I2S amp is used). DAC1 is GPIO25, which is
// the BME280's I2C SCL, so it must stay disabled — see setupSpeaker().
// SD card: onboard microSD slot on its own VSPI bus, separate from the
// display's HSPI bus (display.hpp). See the full pin map in main.cpp.
// GPIO4 is the onboard amp's enable line: LOW = on, HIGH = muted
// (github.com/chipguyhere/ESP32-CYD-Resistive_display README-sound.md,
// verified there on a 3.5" CYD). The amp starts muted, so without driving
// this pin nothing is ever heard.
constexpr int kAmpEnablePin = 4;
// Keep the amp on this long after the last sample so the ~23 ms of audio
// still queued in the DMA buffer isn't cut off.
constexpr uint32_t kAmpOffDelayMs = 200;
constexpr int kSdCsPin = 5;
constexpr int kSdSckPin = 18;
constexpr int kSdMisoPin = 19;
constexpr int kSdMosiPin = 23;

constexpr int kSampleRateHz = 44100;
constexpr float kCo2ToneHz = 3000.0f; // loud, high-frequency (FR-003)
constexpr float kCoToneHz = 1200.0f;  // distinguishable from the CO2 tone (FR-004)
constexpr float kChirpHz = 2000.0f;   // sensor-fault "trouble" chirp
constexpr uint32_t kChirpSamples = kSampleRateHz / 7; // ~140 ms
constexpr uint32_t kSelfTestSamples = kSampleRateHz * 3 / 10; // 0.3 s boot beep
// The 8-bit built-in DAC is the volume bottleneck: tones are generated as
// full-scale square waves (~5.5 dB more RMS than the old 67% sine), and the
// spoken MP3s (peaks around -7 dBFS) get +6 dB, which just reaches 0 dBFS.
constexpr int16_t kToneAmplitude = 32767;
constexpr float kToneGain = 1.0f;
constexpr float kNotificationGain = 2.0f;

// The MP3 decoder calls output->stop() every time a file ends. The stock
// stop() uninstalls the I2S driver, which would silently kill the alarm
// tone after the first spoken notification — and re-running begin() would
// re-enable DAC1 on GPIO25 (BME280 SCL). Keep the driver running instead.
class SpeakerOutput : public AudioOutputI2S {
public:
    SpeakerOutput() : AudioOutputI2S(0, AudioOutputI2S::INTERNAL_DAC) {}
    bool stop() override {
        i2s_zero_dma_buffer(I2S_NUM_0);
        return true;
    }
};

SpeakerOutput* audioOut = nullptr;
bool ampOn = false;
uint32_t lastAudioMs = 0;

void setAmp(bool on) {
    digitalWrite(kAmpEnablePin, on ? LOW : HIGH);
    ampOn = on;
}
SPIClass sdSpi(VSPI);
bool sdAvailable = false;

bool toneActive = false;
Gas toneGas = Gas::CO;
double tonePhase = 0.0;
uint32_t chirpSamplesLeft = 0;
double chirpPhase = 0.0;

AudioFileSourceSD* notificationSource = nullptr;
AudioGeneratorMP3* notificationDecoder = nullptr;
Gas notificationGas = Gas::CO;

// FR-004a: CO outranks CO2 on the one shared speaker.
bool outranks(Gas a, Gas b) {
    return a == Gas::CO && b == Gas::CO2;
}

bool notificationPlaying() {
    return notificationDecoder && notificationDecoder->isRunning();
}

bool audioBusy() {
    return toneActive || notificationPlaying() || chirpSamplesLeft > 0;
}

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
    // The decoder switched the output to the file's sample rate; the tone
    // generator assumes kSampleRateHz (otherwise e.g. a 22.05 kHz file
    // would drop the alarm tone by an octave).
    if (audioOut) {
        audioOut->SetRate(kSampleRateHz);
        audioOut->SetGain(kToneGain);
    }
}

void startTone(Gas gas) {
    // AlarmController emits PLAY_NOTIFICATION(gas, DANGER) and then
    // PLAY_TONE(gas) in the same tick. Killing the notification here
    // unconditionally would cut the spoken danger message off instantly, so
    // only a higher-priority gas's tone preempts a playing notification
    // (CO tone over a CO2 message). Otherwise the notification finishes and
    // the tone takes over right after (see the task loop).
    if (notificationPlaying() && outranks(gas, notificationGas)) {
        stopNotification();
    }
    if (!toneActive || toneGas != gas) {
        tonePhase = 0.0;
    }
    toneActive = true;
    toneGas = gas;
}

void stopTone() {
    toneActive = false;
}

// Writes square-wave samples into the I2S DMA buffer until it's full (or `limit`
// samples were written). ConsumeSample() is non-blocking and returns false
// when the buffer has no room — the phase only advances for samples that
// were actually accepted. Returns the number of samples written.
uint32_t pumpSquare(float freq, double& phase, uint32_t limit) {
    const double increment = 2.0 * PI * freq / kSampleRateHz;
    uint32_t written = 0;
    while (written < limit) {
        const int16_t sample = (phase < PI) ? kToneAmplitude : static_cast<int16_t>(-kToneAmplitude);
        int16_t stereo[2] = {sample, sample};
        if (!audioOut->ConsumeSample(stereo)) {
            break;
        }
        ++written;
        phase += increment;
        if (phase > 2.0 * PI) {
            phase -= 2.0 * PI;
        }
    }
    return written;
}

void pumpTone() {
    pumpSquare((toneGas == Gas::CO2) ? kCo2ToneHz : kCoToneHz, tonePhase, UINT32_MAX);
}

void pumpChirp() {
    chirpSamplesLeft -= pumpSquare(kChirpHz, chirpPhase, chirpSamplesLeft);
}

void startNotification(Gas gas, SeverityLevel level) {
    if (!sdAvailable) {
        return; // FR-013: no SD card -> silently skip, tone alarm unaffected
    }
    const char* path = audioNotificationPath(gas, level);
    if (!path) {
        return; // e.g. CO recovering to Normal (FR-006a) has no file by design
    }
    // Never interrupt a higher-priority alarm tone (a CO2 message must not
    // pause a sounding CO alarm). Display still shows the CO2 state.
    if (toneActive && outranks(toneGas, gas)) {
        return;
    }

    stopNotification();

    notificationSource = new AudioFileSourceSD(path);
    if (!notificationSource->isOpen()) {
        delete notificationSource;
        notificationSource = nullptr;
        return; // FR-013: missing file -> silently skip
    }
    notificationDecoder = new AudioGeneratorMP3();
    audioOut->SetGain(kNotificationGain);
    if (!notificationDecoder->begin(notificationSource, audioOut)) {
        stopNotification();
        return;
    }
    notificationGas = gas;
}

} // namespace

void setupSpeaker() {
    // Muted while the DAC is being configured (avoids a pop).
    digitalWrite(kAmpEnablePin, HIGH);
    pinMode(kAmpEnablePin, OUTPUT);
    ampOn = false;

    audioOut = new SpeakerOutput();
    audioOut->SetGain(kToneGain);
    audioOut->SetOutputModeMono(true);
    // Without begin() ConsumeSample() silently drops every sample.
    audioOut->begin(); // installs I2S in built-in-DAC mode with BOTH DAC pins on
    audioOut->SetRate(kSampleRateHz);

    // Keep only DAC2 (GPIO26 -> onboard amp). Give GPIO25 back to the
    // digital GPIO matrix so Wire.begin() can use it as SCL afterwards.
    i2s_set_dac_mode(I2S_DAC_CHANNEL_LEFT_EN);
    dac_output_disable(DAC_CHANNEL_1);
    rtc_gpio_deinit(GPIO_NUM_25);
}

void audioTaskFunction(void*) {
    // Power-on self-test beep (0.3 s): proves the whole speaker path works
    // on every boot.
    chirpSamplesLeft = kSelfTestSamples;
    chirpPhase = 0.0;

    sdSpi.begin(kSdSckPin, kSdMisoPin, kSdMosiPin, kSdCsPin);
    sdAvailable = SD.begin(kSdCsPin, sdSpi); // FR-013: missing/unreadable card degrades gracefully
    Serial.println(sdAvailable ? "SD card OK" : "SD card not available: spoken notifications disabled");

    // FR reliability: a hung AudioTask (e.g. stuck SD read) would silently
    // mute every alarm, so it's watched by the task watchdog (10 s, panic ->
    // reboot; configured in main.cpp setup()).
    esp_task_wdt_add(nullptr);

    AudioCommand cmd;
    for (;;) {
        // Block on the queue only while idle. While anything is playing,
        // poll without waiting and keep the DMA buffer topped up — the
        // previous fixed 20 ms wait fed only ~50 samples/s, so the alarm
        // tone came out as near-silent clicks.
        const TickType_t wait = audioBusy() ? 0 : pdMS_TO_TICKS(20);
        while (xQueueReceive(audioCommandQueue, &cmd, wait) == pdTRUE) {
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
                    chirpSamplesLeft = 0;
                    break;
                case AudioCommandType::CHIRP:
                    // Low priority: never over an alarm tone or a message.
                    if (!toneActive && !notificationPlaying()) {
                        chirpSamplesLeft = kChirpSamples;
                        chirpPhase = 0.0;
                    }
                    break;
            }
            if (wait != 0) {
                break; // idle path: handle one, then re-evaluate audioBusy()
            }
        }

        // Amp on only while something is (or was just) playing: no idle
        // hiss, and it gives the samples below a live output.
        if (audioBusy()) {
            if (!ampOn) {
                setAmp(true);
            }
            lastAudioMs = millis();
        } else if (ampOn && millis() - lastAudioMs >= kAmpOffDelayMs) {
            setAmp(false);
        }

        if (notificationPlaying()) {
            if (!notificationDecoder->loop()) {
                stopNotification(); // finished or errored; tone (if wanted) resumes next iteration
            }
        } else if (toneActive) {
            chirpSamplesLeft = 0;
            pumpTone();
        } else if (chirpSamplesLeft > 0) {
            pumpChirp();
        }

        esp_task_wdt_reset();

        if (audioBusy()) {
            // DMA holds 8x128 samples (~23 ms at 44.1 kHz); yield briefly so
            // NetworkTask/WiFi on this core still get CPU, then refill.
            vTaskDelay(1);
        }
    }
}
