#include <WeatherService/WeatherService.h>

WeatherData getWeather() {
    WeatherData weatherData = WeatherApi::getWeather();
    return weatherData;
}