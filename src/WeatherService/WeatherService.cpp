#include <WeatherService/WeatherService.h>
#include <WeatherSensor/WeatherSensor.h>

void setupIndoorWeather(WeatherData* weatherData) {
    setupWeatherSensor(weatherData);
}

void loopIndoorWeather(WeatherData* weatherData) {
    loopWeatherSensor(weatherData);
}

void loopOutdoorWeather(WeatherData* weatherData) {
    static int fetchCount = 0;

    // Same ~15-minute cadence as the original core-1 loop() this replaces
    // (900 calls at NetworkTask's 1-second cadence), plus an immediate fetch
    // on the very first call.
    if (fetchCount <= 0) {
        fetchCount = 900;
        WeatherApi::getWeather(weatherData);
    }
    fetchCount--;
}
