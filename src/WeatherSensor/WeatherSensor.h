#ifndef WEATHER_SENSOR_H
#define WEATHER_SENSOR_H
#include <DataObjects/WeatherData.h>

void setupWeatherSensor(WeatherData* weatherData);
void loopWeatherSensor(WeatherData* weatherData);

#endif