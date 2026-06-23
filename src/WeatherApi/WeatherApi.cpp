#include <WeatherApi/WeatherApi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>

static std::map<std::string, String> parseWeatherJson(String jsonStr);

std::map<std::string, String> getWeather() {
    std::map<std::string, String> weather;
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
    weather = parseWeatherJson(response);
    Serial.printf("Temp: %s, Weather: %s, feels like: %s, UV: %s, tempMax: %s, tempMin: %s; ", weather["temp"],weather["weather"],weather["feels_like"],weather["uv"],weather["temp_max"],weather["temp_min"]);
  } else {
    Serial.print("Error: ");
    Serial.println(code);
    Serial.println(response);
  }
  http.end();
  return weather;
}

std::map<std::string, String> parseWeatherJson(String jsonStr) {

    std::map<std::string, String> weather;
    JsonDocument result;
    DeserializationError error = deserializeJson(result, jsonStr);

    if (error) {
        Serial.print("Parse error: ");
        Serial.println(error.c_str());
        return weather;
    }

    weather["temp"] = result["dal"]["getSunV3CurrentObservationsUrlConfig"]["geocode:38.749,-9.199;units:h"]["data"]["temperature"].as<String>();
    weather["weather"] = result["dal"]["getSunV3CurrentObservationsUrlConfig"]["geocode:38.749,-9.199;units:h"]["data"]["wxPhraseLong"].as<String>();
    weather["uv"] = result["dal"]["getSunV3CurrentObservationsUrlConfig"]["geocode:38.749,-9.199;units:h"]["data"]["uvIndex"].as<String>();
    weather["feels_like"] = result["dal"]["getSunV3CurrentObservationsUrlConfig"]["geocode:38.749,-9.199;units:h"]["data"]["temperatureFeelsLike"].as<String>();
    weather["temp_max"] = result["dal"]["getSunV3CurrentObservationsUrlConfig"]["geocode:38.749,-9.199;units:h"]["data"]["temperatureMax24Hour"].as<String>();
    weather["temp_min"] = result["dal"]["getSunV3CurrentObservationsUrlConfig"]["geocode:38.749,-9.199;units:h"]["data"]["temperatureMin24Hour"].as<String>();

    return weather;
}