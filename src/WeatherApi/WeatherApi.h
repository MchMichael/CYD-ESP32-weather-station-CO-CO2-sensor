#ifndef WEATHER_API_H
#define WEATHER_API_H
#include <map>
#include <string>
#include <Arduino.h>

std::map<std::string, String> getWeather();


#endif