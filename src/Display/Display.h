#ifndef DISPLAY_H
#define DISPLAY_H
#include <map>
#include <string>
#include <Arduino.h>
#include <DataObjects/WeatherData.h>

void display_init();
void setWeatherData(WeatherData weatherData);
#endif