#include <WeatherApi/WeatherApi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>

namespace WeatherApi {
  WeatherData parseWeatherJson(String jsonStr);

  WeatherData getWeather() {
      WeatherData weatherData;
      HTTPClient http;
      http.begin(WEATHER_URL);
      http.addHeader("content-type", "application/json");
      const std::string request_payload = R"([
      {
        "name": "getSunV3CurrentObservationsUrlConfig",
        "params": {
          "geocode": ")" WEATHER_GEOCODE R"(",
          "units": "h"
        }
      }
    ])";
    
    int code = http.POST(request_payload.c_str());
    String response = http.getString();
      if (code == 200) {
      weatherData = parseWeatherJson(response);
    } else {
      Serial.print("Error: ");
      Serial.println(code);
      Serial.println(response);
    }
    http.end();
    return weatherData;
  }

  WeatherData parseWeatherJson(String jsonStr) {

      WeatherData weatherData;
      JsonDocument result;
      DeserializationError error = deserializeJson(result, jsonStr);

      if (error) {
          Serial.print("Parse error: ");
          Serial.println(error.c_str());
          return weatherData;
      }

      std::string datakey = std::string("geocode:") + WEATHER_GEOCODE + ";units:h";
      weatherData.temperatureOut = result["dal"]["getSunV3CurrentObservationsUrlConfig"][datakey]["data"]["temperature"].as<float>();
      weatherData.weatherOut = result["dal"]["getSunV3CurrentObservationsUrlConfig"][datakey]["data"]["wxPhraseLong"].as<String>();
      weatherData.uvOut = result["dal"]["getSunV3CurrentObservationsUrlConfig"][datakey]["data"]["uvIndex"].as<float>();
      weatherData.feelsLikeOut = result["dal"]["getSunV3CurrentObservationsUrlConfig"][datakey]["data"]["temperatureFeelsLike"].as<float>();
      weatherData.tempMaxOut = result["dal"]["getSunV3CurrentObservationsUrlConfig"][datakey]["data"]["temperatureMax24Hour"].as<float>();
      weatherData.tempMinOut = result["dal"]["getSunV3CurrentObservationsUrlConfig"][datakey]["data"]["temperatureMin24Hour"].as<float>();

      return weatherData;
  }
}