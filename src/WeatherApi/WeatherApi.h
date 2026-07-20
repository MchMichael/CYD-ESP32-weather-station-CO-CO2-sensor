#ifndef WEATHER_API_H
#define WEATHER_API_H
#include <map>
#include <string>
#include <Arduino.h>
#include <DataObjects/WeatherData.h>


namespace WeatherApi {
    void getWeather(WeatherData* weatherData);   
}

#endif