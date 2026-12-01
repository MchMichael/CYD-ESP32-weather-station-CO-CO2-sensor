#include <WeatherApi/WeatherApi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>

namespace WeatherApi {
  void parseWeatherJson(WeatherData* weatherData, const String& jsonStr);

  // Called only from NetworkTask (core 0) — see src/Tasks/NetworkTask.cpp —
  // never from the core-1 loop(), so this blocking HTTP call can no longer
  // stall gas monitoring/display/touch (FR-014, FR-015).
  void getWeather(WeatherData* weatherData) {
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
      parseWeatherJson(weatherData, response);
    } else {
      Serial.print("Error: ");
      Serial.println(code);
      Serial.println(response);
    }
    http.end();
  }

  void parseWeatherJson(WeatherData* weatherData, const String& jsonStr) {
      JsonDocument result;
      if (DeserializationError error = deserializeJson(result, jsonStr)) {
          Serial.printf("Weather parse error: %s\n", error.c_str());
          return; // keep the last good values
      }

      const std::string datakey = std::string("geocode:") + WEATHER_GEOCODE + ";units:h";
      JsonVariantConst data = result["dal"]["getSunV3CurrentObservationsUrlConfig"][datakey]["data"];
      if (data.isNull()) {
          Serial.println("Weather response has no current observations");
          return;
      }

      weatherData->temperatureOut = data["temperature"];
      weatherData->feelsLikeOut = data["temperatureFeelsLike"];
      weatherData->humidityOut = data["relativeHumidity"];
      weatherData->uvOut = data["uvIndex"];
      weatherData->tempMaxOut = data["temperatureMax24Hour"];
      weatherData->tempMinOut = data["temperatureMin24Hour"];
      snprintf(weatherData->weatherOut, sizeof(weatherData->weatherOut), "%s", data["wxPhraseLong"] | "");
  }
}
