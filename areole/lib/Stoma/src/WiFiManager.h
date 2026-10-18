#pragma once

#include <Arduino.h>
#include <Stoma.h>
#include <Xylem.h>

#if defined(ESP8266)
    #include <ESP8266WiFi.h>
#else
    #include <WiFi.h>
#endif

namespace Stoma {

class WiFiManager {
private:
    const char* ssid;
    const char* password;

public:
    WiFiManager(const char* ssid, const char* password)
        : ssid(ssid), password(password) {}

    void init() {
        WiFi.setOutputPower(10.0);

        logger.i(TAG, "Connecting to: %s", ssid);
        WiFi.mode(WIFI_STA);
        WiFi.begin(ssid, password);

        while (WiFi.status() != WL_CONNECTED) {
            delay(100);
            logger.d(TAG, ".");
        }
        logger.i(TAG, " connected");
    }
};

}
