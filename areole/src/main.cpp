#include <Arduino.h>
#include <Cellular.h>
#include <Stoma.h>
#include <Xylem.h>

Stoma::WiFiManager wifiManager("phloem", "password");
Stoma::RestServer restServer(80);

Cellular::Switch mainsPower(14);
Cellular::Button frontButton(3);

void setup() {
    delay(1000);

    logger.init(9600);
    wifiManager.init();

    // logic
    frontButton.onClick([]() {
        mainsPower.toggle();
    });

    // cellular init
    mainsPower.init();
    frontButton.init();
    logger.i("Main", "Cellular init done");

    delay(500);

    // stoma init
    restServer.init();
    logger.i("Main", "Stoma init done");

    // api setup
    restServer.onPost("/toggle", []() {
        mainsPower.toggle();
    });
    restServer.onGet("/status", []() -> String {
        return mainsPower.isOn() ? "on" : "off";
    });
}

void loop() {
    // cellular ticks
    frontButton.tick();

    // stoma ticks
    restServer.tick();

    delay(10); // yield to background tasks
}
