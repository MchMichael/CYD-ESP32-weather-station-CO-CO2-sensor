#include <WeatherService/WeatherService.h>
#include <WeatherSensor/WeatherSensor.h>

static WeatherData weatherData;
static int weatherDataLoopCount = 0;

WeatherData setupWeather() {
    WeatherApi::getWeather(&weatherData);
    setupWeatherSensor(&weatherData);
    return weatherData;
}

WeatherData loopWeather() {

    weatherDataLoopCount++;
    if (weatherDataLoopCount >= 900) {
        weatherDataLoopCount = 0;
        WeatherApi::getWeather(&weatherData);
    }
    loopWeatherSensor(&weatherData);

    return weatherData;
}

