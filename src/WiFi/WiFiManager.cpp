#include <WiFi/WiFiManager.h>
#include <WiFi.h>
#include <Arduino.h>

void connectWiFi()
{
    Serial.begin(115200);
    WiFi.begin(WIFI_SSID, WIFI_PASS);

    int i = 0;
    while (WiFi.status() != WL_CONNECTED) {
        i++;
        if (i>20) {
            WiFi.reconnect();
            i=0;
        }
        delay(500);
    }
    Serial.println("Wi-Fi connected!");
    Serial.println(WiFi.localIP());
}