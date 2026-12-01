#ifndef WEATHER_DATA_H
#define WEATHER_DATA_H
#include <Arduino.h>

struct WeatherData {
    public:
        float temperatureOut = 0.0f;
        float feelsLikeOut = 0.0f;
        float tempMaxOut = 0.0f;
        float tempMinOut = 0.0f;
        float uvOut = 0.0f;
        float humidityOut = 0.0f;
        // Fixed-size buffer, not String: WeatherData is passed through FreeRTOS
        // queues (xQueueOverwrite/xQueuePeek) as raw bytes — a String's
        // heap-owning pointer would get duplicated by that copy and later
        // double-freed, corrupting the heap.
        char weatherOut[48] = "";

        float temperatureIn = 0.0f;
        float pressureIn = 0.0f;
        float humidityIn = 0.0f;
        float coIns = 0.0f;
        float co2Ins = 0.0f;
        
        WeatherData(); 
};

#endif