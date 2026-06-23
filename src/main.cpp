#include <Arduino.h>
#include <WiFi/WiFiManager.h>
#include <string>
#include <WeatherApi/WeatherApi.h>

const int ledPin = 12; 

int weatherLoopCount = 0;

void setup() {

  connectWiFi();
  getWeather();
  pinMode(ledPin, OUTPUT); 
}

void loop() {
  weatherLoopCount ++;

    Serial.println(weatherLoopCount);
  if (weatherLoopCount == 900) {
    weatherLoopCount = 0;
    getWeather();
  }            
}
