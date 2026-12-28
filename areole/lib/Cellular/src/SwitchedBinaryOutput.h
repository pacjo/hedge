#pragma once

#include <Arduino.h>
#include "Component.h"

namespace Cellular {

class SwitchedBinaryOutput : public Component {
private:
    uint8_t pin;
    bool state;
    bool inverted;

public:
    SwitchedBinaryOutput(uint8_t pin, bool initialState = false, bool inverted = false) :
        pin(pin), state(initialState), inverted(inverted) {}

    void init() override {
        pinMode(pin, OUTPUT);
        setState(state);
    }

    void turnOn() { setState(true); }
    void turnOff() { setState(false); }
    void toggle() { setState(!state); }
    bool isOn() const { return state; }

private:
    void setState(bool state) {
        this->state = state;
        digitalWrite(pin, (state != inverted) ? HIGH : LOW);
    }
};

}
