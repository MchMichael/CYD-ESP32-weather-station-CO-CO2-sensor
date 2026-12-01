#include <Arduino.h>
#include <vector>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>
#include <lvgl.h>
#include <esp_task_wdt.h>
#include <esp_system.h>

#include <WeatherService/WeatherService.h>
#include <Display/Display.h>
#include <DataObjects/WeatherData.h>
#include <DataObjects/GasReading.h>
#include <DataObjects/AlarmTypes.h>
#include "DataObjects/Queues.h"
#include <AlarmController/AlarmController.h>
#include <CO2Sensor/CO2Sensor.h>
#include <COSensor/COSensor.h>
#include <Speaker/Speaker.h>
#include <Tasks/NetworkTask.h>

// Full GPIO pin map for this feature (research.md §5 / plan.md Project
// Structure). Existing pins (I2C, display/touch SPI) are unchanged and
// listed here only for one-glance reference; they're still configured in
// WeatherSensor.cpp and display.hpp respectively.
//   I2C (BME280, existing):        SDA=32  SCL=25
//   Display/touch SPI (existing):  SCLK=14 MOSI=13 MISO=12 DC=2 CS=15 BL=27 TouchCS=33
//   CO2 UART (Serial2):            RX=16   TX=17            (src/CO2Sensor/CO2Sensor.cpp; not
//                                                             broken out to a connector on this
//                                                             Sunton 3.5" board — soldered to the
//                                                             onboard RGB status LED's green/blue
//                                                             legs, which this project doesn't use)
//   CO UART1 (RX-only):            RX=35                    (src/COSensor/COSensor.cpp; GPIO35/39
//                                                             are input-only — research.md §4)
//   Speaker (tone + MP3):          GPIO26 built-in DAC2 -> onboard amp -> SPEAKER connector;
//                                  GPIO4 = amp enable (LOW = on, HIGH = mute)
//                                                           (src/Speaker/Speaker.cpp; DAC1/GPIO25 kept off — it's SCL)
//   SD card (separate VSPI bus):   SCLK=18 MISO=19 MOSI=23 CS=5 (src/Speaker/Speaker.cpp)

QueueHandle_t weatherQueue = nullptr;
QueueHandle_t audioCommandQueue = nullptr;

static AlarmController alarmController;
static WeatherData weatherData;

// A dropped command must not leave AlarmController believing the tone is
// playing when it isn't (silent DANGER alarm). On any failed send, the
// controller re-emits its desired tone state on the next 1 Hz tick.
static void sendAudioCommands(const std::vector<AudioCommand>& commands) {
  for (const AudioCommand& cmd : commands) {
    if (xQueueSend(audioCommandQueue, &cmd, pdMS_TO_TICKS(10)) != pdTRUE) {
      Serial.println("audioCommandQueue full, command dropped; resyncing next tick");
      alarmController.invalidateAudioState();
    }
  }
}

// Task watchdog: if loop() (sensors + alarm logic + UI) or AudioTask stops
// running for this long, the chip reboots instead of silently ceasing to
// monitor CO. After a reboot CO shows SENSOR FAULT for ~1 s until the first
// frame, then a still-dangerous level re-triggers the alarm immediately.
// Must stay well above the worst-case loop() iteration (MH-Z19 timeout is
// 500 ms, LVGL full redraw ~100-200 ms).
constexpr uint32_t kWatchdogTimeoutS = 10;

void setup() {
  Serial.begin(115200);
  if (esp_reset_reason() == ESP_RST_TASK_WDT) {
    Serial.println("WARNING: previous reset was caused by the task watchdog");
  }
  esp_task_wdt_init(kWatchdogTimeoutS, true); // reconfigures the already-running TWDT
  display_init();

  // Foundational: the two inter-task queues (contracts/task-queues.md).
  weatherQueue = xQueueCreate(1, sizeof(WeatherData));
  audioCommandQueue = xQueueCreate(8, sizeof(AudioCommand));

  setupSpeaker(); // before AudioTask and before Wire.begin() on GPIO25 (see Speaker.h)

  // Both bursty/intermittent tasks share core 0; the deterministic 1 Hz
  // sensor/alarm/UI tick below stays alone on core 1 (research.md §1, §2).
  xTaskCreatePinnedToCore(audioTaskFunction, "AudioTask", 8192, nullptr, 1, nullptr, 0);
  xTaskCreatePinnedToCore(networkTaskFunction, "NetworkTask", 8192, nullptr, 1, nullptr, 0);

  setupIndoorWeather(&weatherData);
  setupCO2Sensor();
  setupCOSensor();

  lv_timer_handler();

  esp_task_wdt_add(nullptr); // the Arduino loop task (core 1)
}

void loop() {
  esp_task_wdt_reset();
  static uint32_t lastSensorRead = 0;
  static uint32_t lastLvTick = 0;
  uint32_t now = millis();

  if (now - lastSensorRead >= 1000) {
    lastSensorRead = now;

    // Indoor environment (BME280) shares this 1 Hz cadence with the gas
    // sensors (data-model.md's IndoorEnvironmentReading note).
    loopIndoorWeather(&weatherData);

    GasReading co = readCOSensor();
    GasReading co2 = readCO2Sensor();

    if (consumeSilenceRequest()) {
      std::vector<AudioCommand> silenceCommands;
      alarmController.silenceAll(now, silenceCommands);
      sendAudioCommands(silenceCommands);
    }

    std::vector<AudioCommand> commands;
    alarmController.update(co, co2, now, commands);
    sendAudioCommands(commands);

    // GasReading.level is "valid only when status == OK" and only
    // AlarmController knows it (hysteresis) — fill it in for the display.
    co.level = alarmController.level(Gas::CO);
    co2.level = alarmController.level(Gas::CO2);

    // Non-blocking: never waits on NetworkTask, even if it's mid-fetch or
    // WiFi is down (FR-014/FR-015; contracts/task-queues.md's weatherQueue).
    WeatherData outdoorSnapshot;
    if (xQueuePeek(weatherQueue, &outdoorSnapshot, 0) == pdTRUE) {
      weatherData.temperatureOut = outdoorSnapshot.temperatureOut;
      weatherData.feelsLikeOut = outdoorSnapshot.feelsLikeOut;
      weatherData.tempMaxOut = outdoorSnapshot.tempMaxOut;
      weatherData.tempMinOut = outdoorSnapshot.tempMinOut;
      weatherData.uvOut = outdoorSnapshot.uvOut;
      weatherData.humidityOut = outdoorSnapshot.humidityOut;
      memcpy(weatherData.weatherOut, outdoorSnapshot.weatherOut, sizeof(weatherData.weatherOut));
    }

    weatherData.coIns = co.ppm;
    weatherData.co2Ins = co2.ppm;

    setWeatherData(weatherData);
    setGasStatus(co, co2);
    setAlarmDisplay(alarmController.state(Gas::CO), alarmController.state(Gas::CO2));
    setSilenceButtonVisible(alarmController.canSilence());
  }

  uint32_t elapsed = now - lastLvTick;
  if (elapsed > 0) {
    lv_tick_inc(elapsed);
    lastLvTick = now;
  }

  lv_timer_handler();
  delay(5);
}
