#include "EsphomeApi.h"

#include <Xylem.h>
#include <stdio.h>
#include <string.h>

#if defined(ESP8266) || defined(ESP32)
    #include "esphome.pb.h"
    #include <pb_decode.h>
    #include <pb_encode.h>
#endif

#if defined(ESP8266)
    #include <ESP8266mDNS.h>
#elif defined(ESP32)
    #include <ESPmDNS.h>
#endif

namespace Stoma {

namespace {
inline constexpr const char* API_TAG = "EsphomeApi";
inline constexpr uint32_t API_VERSION_MAJOR = 1;
inline constexpr uint32_t API_VERSION_MINOR = 13;
inline constexpr const char* SERVER_INFO = "areole";

#if defined(ESP8266) || defined(ESP32)
enum MessageType : uint32_t {
    HELLO_REQUEST = 1,
    HELLO_RESPONSE = 2,
    AUTHENTICATION_REQUEST = 3,
    AUTHENTICATION_RESPONSE = 4,
    DISCONNECT_REQUEST = 5,
    DISCONNECT_RESPONSE = 6,
    PING_REQUEST = 7,
    PING_RESPONSE = 8,
    DEVICE_INFO_REQUEST = 9,
    DEVICE_INFO_RESPONSE = 10,
    LIST_ENTITIES_REQUEST = 11,
    LIST_ENTITIES_BINARY_SENSOR_RESPONSE = 12,
    LIST_ENTITIES_SWITCH_RESPONSE = 17,
    LIST_ENTITIES_DONE_RESPONSE = 19,
    SUBSCRIBE_STATES_REQUEST = 20,
    BINARY_SENSOR_STATE_RESPONSE = 21,
    SWITCH_STATE_RESPONSE = 26,
    SWITCH_COMMAND_REQUEST = 33,
};

template <size_t N>
void copyString(char (&dst)[N], const char* src) {
    if (src == nullptr) {
        dst[0] = '\0';
        return;
    }
    snprintf(dst, N, "%s", src);
}

template <typename T>
bool encodePayload(uint8_t* buffer, size_t capacity, const pb_msgdesc_t* fields,
                   const T& message, size_t* written) {
    pb_ostream_t stream = pb_ostream_from_buffer(buffer, capacity);
    if (!pb_encode(&stream, fields, &message)) return false;
    *written = stream.bytes_written;
    return true;
}
#endif
}

#if defined(ESP8266) || defined(ESP32)
EsphomeApi::EsphomeApi(uint16_t port) : server(port), port(port) {}

void EsphomeApi::begin(const char* deviceName, const char* friendlyName,
                       const SwitchEntity* entityTable, size_t entityCount,
                       const BinarySensorEntity* binarySensorTable, size_t binarySensorCount) {
    this->deviceName = deviceName;
    this->friendlyName = friendlyName;
    this->entities = entityTable;
    this->entityCount = entityCount < MAX_SWITCHES ? entityCount : MAX_SWITCHES;
    this->binarySensors = binarySensorTable;
    this->binarySensorCount = binarySensorCount < MAX_BINARY_SENSORS ? binarySensorCount : MAX_BINARY_SENSORS;
    if (entityCount > MAX_SWITCHES) {
        logger.w(API_TAG, "too many switches (%u), keeping %u", (unsigned) entityCount,
                 (unsigned) MAX_SWITCHES);
    }
    if (binarySensorCount > MAX_BINARY_SENSORS) {
        logger.w(API_TAG, "too many binary sensors (%u), keeping %u", (unsigned) binarySensorCount,
                 (unsigned) MAX_BINARY_SENSORS);
    }

    uint8_t mac[6] = {};
    WiFi.macAddress(mac);
    snprintf(macPretty, sizeof(macPretty), "%02X:%02X:%02X:%02X:%02X:%02X",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    snprintf(macPlain, sizeof(macPlain), "%02x%02x%02x%02x%02x%02x",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);

    server.begin();
#if defined(ESP8266)
    server.setNoDelay(true);
#endif
    resetClient();

    if (MDNS.begin(deviceName)) {
#if defined(ESP8266)
        // ESP8266 mDNS always prepends the underscore itself, so pass the bare names.
        auto service = MDNS.addService(deviceName, "esphomelib", "tcp", port);
        if (service != nullptr) {
            MDNS.addServiceTxt(service, "version", SERVER_INFO);
            MDNS.addServiceTxt(service, "mac", macPlain);
            MDNS.addServiceTxt(service, "platform", "ESP8266");
            MDNS.addServiceTxt(service, "board", "areole");
            MDNS.addServiceTxt(service, "network", "wifi");
            if (friendlyName != nullptr && friendlyName[0] != '\0') {
                MDNS.addServiceTxt(service, "friendly_name", friendlyName);
            }
        } else {
            logger.w(API_TAG, "mDNS addService failed");
        }
#else
        MDNS.addService("esphomelib", "tcp", port);
        MDNS.addServiceTxt("esphomelib", "tcp", "version", SERVER_INFO);
        MDNS.addServiceTxt("esphomelib", "tcp", "mac", macPlain);
        MDNS.addServiceTxt("esphomelib", "tcp", "platform", "ESP32");
        MDNS.addServiceTxt("esphomelib", "tcp", "board", "areole");
        MDNS.addServiceTxt("esphomelib", "tcp", "network", "wifi");
        if (friendlyName != nullptr && friendlyName[0] != '\0') {
            MDNS.addServiceTxt("esphomelib", "tcp", "friendly_name", friendlyName);
        }
#endif
    } else {
        logger.w(API_TAG, "mDNS init failed");
    }

    logger.i(API_TAG, "ESPHome API on port %u as '%s' (%u switches)",
             (unsigned) port, deviceName, (unsigned) this->entityCount);
}

void EsphomeApi::tick() {
#if defined(ESP8266)
    MDNS.update();
#endif

    if (!client.connected()) {
        if (client) client.stop();
        WiFiClient incoming = server.accept();
        if (incoming) {
            client = incoming;
#if defined(ESP8266)
            client.setNoDelay(true);
#endif
            resetClient();
            logger.i(API_TAG, "client connected");
        }
    }

    if (!client.connected()) return;

    // consume whatever arrived, one byte at a time
    while (client.connected() && client.available() > 0) {
        int byte = client.read();
        if (byte < 0) break;
        if (!consumeRx(static_cast<uint8_t>(byte))) {
            logger.w(API_TAG, "bad frame, dropping client");
            dropClient();
            return;
        }
        if (!client.connected()) return;
    }

    if (!subscribed || !client.connected()) return;

    for (size_t i = 0; i < entityCount; i++) {
        bool current = entities[i].get != nullptr && entities[i].get();
        if (!stateSent[i] || current != lastState[i]) {
            sendSwitchState(i, current);
        }
    }
    for (size_t i = 0; i < binarySensorCount; i++) {
        bool current = binarySensors[i].get != nullptr && binarySensors[i].get();
        if (!binaryStateSent[i] || current != lastBinaryState[i]) {
            sendBinarySensorState(i, current);
        }
    }
}

void EsphomeApi::resetFrame() {
    rxState = RX_INDICATOR;
    rxLength = 0;
    rxType = 0;
    rxValue = 0;
    rxShift = 0;
    rxPos = 0;
}

void EsphomeApi::resetClient() {
    subscribed = false;
    resetFrame();
    for (size_t i = 0; i < MAX_SWITCHES; i++) {
        stateSent[i] = false;
        lastState[i] = false;
    }
    for (size_t i = 0; i < MAX_BINARY_SENSORS; i++) {
        binaryStateSent[i] = false;
        lastBinaryState[i] = false;
    }
}

void EsphomeApi::dropClient() {
    if (client) client.stop();
    resetClient();
}

bool EsphomeApi::consumeRx(uint8_t byte) {
    switch (rxState) {
        case RX_INDICATOR:
            if (byte != 0x00) return false;
            rxState = RX_LENGTH;
            rxValue = 0;
            rxShift = 0;
            return true;

        case RX_LENGTH:
        case RX_TYPE: {
            if (rxShift > 28) return false;
            rxValue |= static_cast<uint32_t>(byte & 0x7f) << rxShift;
            if ((byte & 0x80) != 0) {
                rxShift += 7;
                return true;
            }
            if (rxState == RX_LENGTH) {
                rxLength = rxValue;
                rxValue = 0;
                rxShift = 0;
                rxState = RX_TYPE;
                return true;
            }
            rxType = rxValue;
            rxPos = 0;
            rxValue = 0;
            rxShift = 0;
            if (rxLength > RX_PAYLOAD_MAX) {
                rxState = RX_DISCARD;
                return true;
            }
            rxState = RX_PAYLOAD;
            if (rxLength == 0) {
                handleMessage(rxType, rxPayload, 0);
                resetFrame();
            }
            return true;
        }

        case RX_PAYLOAD:
            rxPayload[rxPos++] = byte;
            if (rxPos >= rxLength) {
                handleMessage(rxType, rxPayload, rxLength);
                resetFrame();
            }
            return true;

        case RX_DISCARD:
            rxPos++;
            if (rxPos >= rxLength) resetFrame();
            return true;
    }
    return false;
}

void EsphomeApi::handleMessage(uint32_t type, const uint8_t* payload, size_t length) {
    switch (type) {
        case HELLO_REQUEST:
            sendHelloResponse();
            break;
        case AUTHENTICATION_REQUEST:
            sendEmpty(AUTHENTICATION_RESPONSE);
            break;
        case DISCONNECT_REQUEST:
            sendEmpty(DISCONNECT_RESPONSE);
            client.flush();
            dropClient();
            break;
        case PING_REQUEST:
            sendEmpty(PING_RESPONSE);
            break;
        case DEVICE_INFO_REQUEST:
            sendDeviceInfo();
            break;
        case LIST_ENTITIES_REQUEST:
            sendListEntities();
            break;
        case SUBSCRIBE_STATES_REQUEST:
            subscribed = true;
            sendAllStates();
            break;
        case SWITCH_COMMAND_REQUEST:
            handleSwitchCommand(payload, length);
            break;
        default:
            logger.d(API_TAG, "ignoring message type %u", (unsigned) type);
            break;
    }
}

void EsphomeApi::handleSwitchCommand(const uint8_t* payload, size_t length) {
    if (length == 0) return;
    SwitchCommandRequest cmd = SwitchCommandRequest_init_zero;
    pb_istream_t stream = pb_istream_from_buffer(payload, length);
    if (!pb_decode(&stream, SwitchCommandRequest_fields, &cmd)) {
        logger.w(API_TAG, "bad switch command payload");
        return;
    }
    for (size_t i = 0; i < entityCount; i++) {
        if (entities[i].key != cmd.key) continue;
        if (entities[i].set != nullptr) entities[i].set(cmd.state);
        bool state = entities[i].get != nullptr && entities[i].get();
        sendSwitchState(i, state);
        return;
    }
    logger.d(API_TAG, "command for unknown key %08x", (unsigned) cmd.key);
}

void EsphomeApi::sendHelloResponse() {
    HelloResponse msg = HelloResponse_init_zero;
    msg.api_version_major = API_VERSION_MAJOR;
    msg.api_version_minor = API_VERSION_MINOR;
    copyString(msg.server_info, SERVER_INFO);
    copyString(msg.name, deviceName);
    size_t length = 0;
    if (encodePayload(txPayload, sizeof(txPayload), HelloResponse_fields, msg, &length)) {
        sendMessage(HELLO_RESPONSE, txPayload, length);
    }
}

void EsphomeApi::sendDeviceInfo() {
    DeviceInfoResponse msg = DeviceInfoResponse_init_zero;
    copyString(msg.name, deviceName);
    copyString(msg.mac_address, macPretty);
    copyString(msg.esphome_version, SERVER_INFO);
    copyString(msg.compilation_time, __DATE__ " " __TIME__);
    copyString(msg.model, "areole");
    copyString(msg.manufacturer, "areole");
    copyString(msg.friendly_name, friendlyName != nullptr ? friendlyName : deviceName);
    size_t length = 0;
    if (encodePayload(txPayload, sizeof(txPayload), DeviceInfoResponse_fields, msg, &length)) {
        sendMessage(DEVICE_INFO_RESPONSE, txPayload, length);
    }
}

void EsphomeApi::sendListEntities() {
    for (size_t i = 0; i < binarySensorCount; i++) {
        ListEntitiesBinarySensorResponse msg = ListEntitiesBinarySensorResponse_init_zero;
        copyString(msg.object_id, binarySensors[i].objectId);
        msg.key = binarySensors[i].key;
        copyString(msg.name, binarySensors[i].name);
        size_t length = 0;
        if (!encodePayload(txPayload, sizeof(txPayload), ListEntitiesBinarySensorResponse_fields, msg, &length)) continue;
        if (!sendMessage(LIST_ENTITIES_BINARY_SENSOR_RESPONSE, txPayload, length)) return;
    }
    for (size_t i = 0; i < entityCount; i++) {
        ListEntitiesSwitchResponse msg = ListEntitiesSwitchResponse_init_zero;
        copyString(msg.object_id, entities[i].objectId);
        msg.key = entities[i].key;
        copyString(msg.name, entities[i].name);
        size_t length = 0;
        if (!encodePayload(txPayload, sizeof(txPayload), ListEntitiesSwitchResponse_fields, msg, &length)) continue;
        if (!sendMessage(LIST_ENTITIES_SWITCH_RESPONSE, txPayload, length)) return;
    }
    sendEmpty(LIST_ENTITIES_DONE_RESPONSE);
}

void EsphomeApi::sendAllStates() {
    for (size_t i = 0; i < entityCount; i++) {
        bool state = entities[i].get != nullptr && entities[i].get();
        sendSwitchState(i, state);
    }
    for (size_t i = 0; i < binarySensorCount; i++) {
        bool state = binarySensors[i].get != nullptr && binarySensors[i].get();
        sendBinarySensorState(i, state);
    }
}

void EsphomeApi::sendBinarySensorState(size_t index, bool state) {
    if (index >= binarySensorCount) return;
    BinarySensorStateResponse msg = BinarySensorStateResponse_init_zero;
    msg.key = binarySensors[index].key;
    msg.state = state;
    size_t length = 0;
    if (encodePayload(txPayload, sizeof(txPayload), BinarySensorStateResponse_fields, msg, &length) &&
        sendMessage(BINARY_SENSOR_STATE_RESPONSE, txPayload, length)) {
        binaryStateSent[index] = true;
        lastBinaryState[index] = state;
    }
}

void EsphomeApi::sendSwitchState(size_t index, bool state) {
    if (index >= entityCount) return;
    SwitchStateResponse msg = SwitchStateResponse_init_zero;
    msg.key = entities[index].key;
    msg.state = state;
    size_t length = 0;
    if (encodePayload(txPayload, sizeof(txPayload), SwitchStateResponse_fields, msg, &length) &&
        sendMessage(SWITCH_STATE_RESPONSE, txPayload, length)) {
        stateSent[index] = true;
        lastState[index] = state;
    }
}

bool EsphomeApi::sendEmpty(uint32_t type) {
    return sendMessage(type, nullptr, 0);
}

bool EsphomeApi::sendMessage(uint32_t type, const uint8_t* payload, size_t length) {
    if (!client.connected()) return false;

    uint8_t header[8];
    size_t headerLen = 0;
    header[headerLen++] = 0x00;

    uint32_t len = static_cast<uint32_t>(length);
    do {
        uint8_t byte = len & 0x7f;
        len >>= 7;
        if (len != 0) byte |= 0x80;
        header[headerLen++] = byte;
    } while (len != 0);

    uint32_t msgType = type;
    do {
        uint8_t byte = msgType & 0x7f;
        msgType >>= 7;
        if (msgType != 0) byte |= 0x80;
        header[headerLen++] = byte;
    } while (msgType != 0);

    if (client.write(header, headerLen) != headerLen) {
        logger.w(API_TAG, "write failed, dropping client");
        dropClient();
        return false;
    }
    if (length > 0 && client.write(payload, length) != length) {
        logger.w(API_TAG, "write failed, dropping client");
        dropClient();
        return false;
    }
    return true;
}

#else

EsphomeApi::EsphomeApi(uint16_t port) : port(port) {}

void EsphomeApi::begin(const char* deviceName, const char* friendlyName,
                       const SwitchEntity* entityTable, size_t entityCount,
                       const BinarySensorEntity* binarySensorTable, size_t binarySensorCount) {
    (void) deviceName;
    (void) friendlyName;
    (void) entityTable;
    (void) entityCount;
    (void) binarySensorTable;
    (void) binarySensorCount;
}

void EsphomeApi::tick() {}

#endif  // ESP8266 || ESP32

}
