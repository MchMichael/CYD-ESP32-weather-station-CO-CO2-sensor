#include <Arduino.h>
#include <WiFi/WiFiManager.h>
#include <string>
#include <WeatherService/WeatherService.h>
#include <Display/Display.h>
#include <lvgl.h>

int weatherLoopCount = 0;

void setup() {

  display_init();
  connectWiFi();
  
  setWeatherData(setupWeather());
  lv_timer_handler();
}


void loop() {
  static uint32_t lastSensorRead = 0;
  static uint32_t lastLvTick = 0;
  uint32_t now = millis();

  if (now - lastSensorRead >= 1000) {
    lastSensorRead = now;
    setWeatherData(loopWeather());
  }

  uint32_t elapsed = now - lastLvTick;
  if (elapsed > 0) {
    lv_tick_inc(elapsed);
    lastLvTick = now;
  }

  lv_timer_handler();
  delay(5);
}