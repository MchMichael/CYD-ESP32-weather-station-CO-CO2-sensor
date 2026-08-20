#ifndef WEATHER_SERVICE_H
#define WEATHER_SERVICE_H
#include <WeatherApi/WeatherApi.h>
#include <DataObjects/WeatherData.h>

// Indoor sensor (BME280) — call once per 1 Hz tick on core 1, alongside the
// gas sensors (data-model.md: shares the same sensor-loop timing).
void setupIndoorWeather(WeatherData* weatherData);
void loopIndoorWeather(WeatherData* weatherData);

// Outdoor weather (network fetch) — call only from NetworkTask (core 0), once
// per second from a vTaskDelay(1s) loop. Fetches immediately on the first
// call, then re-fetches roughly every 15 minutes after that (FR-014).
void loopOutdoorWeather(WeatherData* weatherData);

#endif
