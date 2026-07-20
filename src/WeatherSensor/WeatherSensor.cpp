#include "WeatherSensor.h"
#include <Wire.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_BME280.h>

Adafruit_BME280 bme;

void mapDataToWeatherData(WeatherData* weatherData) {
    weatherData->temperatureIn = bme.readTemperature();
    weatherData->humidityIn = bme.readHumidity();
    weatherData->pressureIn = bme.readPressure() / 133.322; // Convert Pa to hPa
}

void setupWeatherSensor(WeatherData* weatherData) {
    Wire.begin(32, 25);
    Wire.setClock(100000);
    if (!bme.begin(0x76)) {
        return;
    }

    mapDataToWeatherData(weatherData);
}

void loopWeatherSensor(WeatherData* weatherData) {
    mapDataToWeatherData(weatherData);
}

