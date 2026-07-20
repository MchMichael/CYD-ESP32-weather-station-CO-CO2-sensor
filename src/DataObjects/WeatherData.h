#ifndef WEATHER_DATA_H
#define WEATHER_DATA_H
#include <Arduino.h>

struct WeatherData {
    public:
        float temperatureOut;
        float feelsLikeOut;
        float tempMaxOut;
        float tempMinOut;
        float uvOut;
        String weatherOut;

        float temperatureIn;
        float pressureIn;
        float humidityIn;
        float coIns;
        float co2Ins;
        
        WeatherData(); 
};

#endif