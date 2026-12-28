#pragma once

#include <Arduino.h>
#include <stdint.h>
#include <stddef.h>

#if defined(ESP8266)
    #include <ESP8266WiFi.h>
#elif defined(ESP32)
    #include <WiFi.h>
#endif

namespace Stoma {

struct SwitchEntity {
    const char* objectId;
    const char* name;
    uint32_t key;
    bool (*get)();
    void (*set)(bool state);
};

struct BinarySensorEntity {
    const char* objectId;
    const char* name;
    uint32_t key;
    bool (*get)();
};

// Minimal plaintext subset of the ESPHome native API (port 6053)
class EsphomeApi {
public:
    explicit EsphomeApi(uint16_t port = 6053);

    void begin(const char* deviceName, const char* friendlyName,
               const SwitchEntity* entityTable, size_t entityCount,
               const BinarySensorEntity* binarySensorTable = nullptr,
               size_t binarySensorCount = 0);

    void tick();

private:
#if defined(ESP8266) || defined(ESP32)
    static constexpr size_t MAX_SWITCHES = 24;
    static constexpr size_t MAX_BINARY_SENSORS = 8;
    static constexpr size_t RX_PAYLOAD_MAX = 192;
    static constexpr size_t TX_PAYLOAD_MAX = 256;

    enum RxState : uint8_t {
        RX_INDICATOR,
        RX_LENGTH,
        RX_TYPE,
        RX_PAYLOAD,
        RX_DISCARD,
    };

    void resetFrame();
    void resetClient();
    bool consumeRx(uint8_t byte);
    void handleMessage(uint32_t type, const uint8_t* payload, size_t length);
    void handleSwitchCommand(const uint8_t* payload, size_t length);

    void sendHelloResponse();
    void sendDeviceInfo();
    void sendListEntities();
    void sendAllStates();
    void sendSwitchState(size_t index, bool state);
    void sendBinarySensorState(size_t index, bool state);
    bool sendEmpty(uint32_t type);
    bool sendMessage(uint32_t type, const uint8_t* payload, size_t length);
    void dropClient();

    WiFiServer server;
    WiFiClient client;

    const char* deviceName = nullptr;
    const char* friendlyName = nullptr;
    const SwitchEntity* entities = nullptr;
    size_t entityCount = 0;
    const BinarySensorEntity* binarySensors = nullptr;
    size_t binarySensorCount = 0;
    uint16_t port;

    char macPretty[18] = {};
    char macPlain[13] = {};

    RxState rxState = RX_INDICATOR;
    uint32_t rxLength = 0;
    uint32_t rxType = 0;
    uint32_t rxValue = 0;
    uint8_t rxShift = 0;
    size_t rxPos = 0;
    uint8_t rxPayload[RX_PAYLOAD_MAX] = {};
    uint8_t txPayload[TX_PAYLOAD_MAX] = {};

    bool subscribed = false;
    bool stateSent[MAX_SWITCHES] = {};
    bool lastState[MAX_SWITCHES] = {};
    bool binaryStateSent[MAX_BINARY_SENSORS] = {};
    bool lastBinaryState[MAX_BINARY_SENSORS] = {};
#else
    // TODO: stub for now, remove or implement for final
    uint16_t port;
#endif
};

}
