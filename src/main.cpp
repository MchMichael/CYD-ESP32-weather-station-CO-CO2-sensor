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
  setWeatherData(getWeather());
  lv_timer_handler();
}

void loop() {
  weatherLoopCount ++;

  if (weatherLoopCount == 900) {
    weatherLoopCount = 0;
    setWeatherData(getWeather());
    lv_timer_handler();
  }
          
  delay(1000);
}
