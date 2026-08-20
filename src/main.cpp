#include <Arduino.h>
#include <vector>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>
#include <lvgl.h>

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
//   CO2 UART (Serial2):            RX=16   TX=17            (src/CO2Sensor/CO2Sensor.cpp)
//   CO software-serial (RX-only):  RX=35                    (src/COSensor/COSensor.cpp; GPIO35/39
//                                                             are input-only — research.md §4)
//   I2S speaker (tone + MP3):      BCLK=26 LRC=22  DOUT=21  (src/Speaker/Speaker.cpp)
//   SD card (separate VSPI bus):   SCLK=18 MISO=19 MOSI=23 CS=4 (src/Speaker/Speaker.cpp)

QueueHandle_t weatherQueue = nullptr;
QueueHandle_t audioCommandQueue = nullptr;

static AlarmController alarmController;
static WeatherData weatherData;

void setup() {
  display_init();

  // Foundational: the two inter-task queues (contracts/task-queues.md).
  weatherQueue = xQueueCreate(1, sizeof(WeatherData));
  audioCommandQueue = xQueueCreate(8, sizeof(AudioCommand));

  // Both bursty/intermittent tasks share core 0; the deterministic 1 Hz
  // sensor/alarm/UI tick below stays alone on core 1 (research.md §1, §2).
  xTaskCreatePinnedToCore(audioTaskFunction, "AudioTask", 4096, nullptr, 1, nullptr, 0);
  xTaskCreatePinnedToCore(networkTaskFunction, "NetworkTask", 8192, nullptr, 1, nullptr, 0);

  setupIndoorWeather(&weatherData);
  setupCO2Sensor();
  setupCOSensor();

  lv_timer_handler();
}

void loop() {
  static uint32_t lastSensorRead = 0;
  static uint32_t lastLvTick = 0;
  uint32_t now = millis();

  if (now - lastSensorRead >= 1000) {
    lastSensorRead = now;

    // Indoor environment (BME280) shares this 1 Hz cadence with the gas
    // sensors (data-model.md's IndoorEnvironmentReading note).
    loopIndoorWeather(&weatherData);

    const GasReading co = readCOSensor();
    const GasReading co2 = readCO2Sensor();

    if (consumeSilenceRequest()) {
      std::vector<AudioCommand> silenceCommands;
      alarmController.silenceAll(now, silenceCommands);
      for (const AudioCommand& cmd : silenceCommands) {
        xQueueSend(audioCommandQueue, &cmd, 0);
      }
    }

    std::vector<AudioCommand> commands;
    alarmController.update(co, co2, now, commands);
    for (const AudioCommand& cmd : commands) {
      xQueueSend(audioCommandQueue, &cmd, 0);
    }

    // Non-blocking: never waits on NetworkTask, even if it's mid-fetch or
    // WiFi is down (FR-014/FR-015; contracts/task-queues.md's weatherQueue).
    WeatherData outdoorSnapshot;
    if (xQueuePeek(weatherQueue, &outdoorSnapshot, 0) == pdTRUE) {
      weatherData.temperatureOut = outdoorSnapshot.temperatureOut;
      weatherData.feelsLikeOut = outdoorSnapshot.feelsLikeOut;
      weatherData.tempMaxOut = outdoorSnapshot.tempMaxOut;
      weatherData.tempMinOut = outdoorSnapshot.tempMinOut;
      weatherData.uvOut = outdoorSnapshot.uvOut;
      weatherData.weatherOut = outdoorSnapshot.weatherOut;
    }

    weatherData.coIns = co.ppm;
    weatherData.co2Ins = co2.ppm;

    setWeatherData(weatherData);
    setGasStatus(co, co2);
    setAlarmDisplay(alarmController.state(Gas::CO), alarmController.state(Gas::CO2));
  }

  uint32_t elapsed = now - lastLvTick;
  if (elapsed > 0) {
    lv_tick_inc(elapsed);
    lastLvTick = now;
  }

  lv_timer_handler();
  delay(5);
}
