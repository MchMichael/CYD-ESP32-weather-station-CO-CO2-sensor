#ifndef WEATHER_SERVICE_H
#define WEATHER_SERVICE_H
#include <WeatherApi/WeatherApi.h>
#include <DataObjects/WeatherData.h>

WeatherData setupWeather();
WeatherData loopWeather();

#endif