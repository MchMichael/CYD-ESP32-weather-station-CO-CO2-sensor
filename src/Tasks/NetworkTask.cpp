#include "Tasks/NetworkTask.h"
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <WiFi/WiFiManager.h>
#include <WeatherService/WeatherService.h>
#include <DataObjects/WeatherData.h>
#include "DataObjects/Queues.h"

void networkTaskFunction(void*) {
    connectWiFi();

    WeatherData weatherData;
    for (;;) {
        loopOutdoorWeather(&weatherData);
        xQueueOverwrite(weatherQueue, &weatherData); // mailbox: MainTask peeks non-blockingly
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
