/**
 * @file RGBLed.cpp
 * @brief HAL_RGBLed implementation - see RGBLed.h.
 */

#include "RGBLed.h"
#include <Arduino.h>

void HAL_RGBLed::begin(int pin) {
    _pin = pin;
    off();
}

void HAL_RGBLed::setColor(uint8_t r, uint8_t g, uint8_t b) {
    neopixelWrite(_pin, r, g, b);
}

void HAL_RGBLed::off() {
    setColor(0, 0, 0);
}

void HAL_RGBLed::yellow() {
    setColor(40, 40, 0);
}

void HAL_RGBLed::red() {
    setColor(40, 0, 0);
}

void HAL_RGBLed::green() {
    setColor(0, 40, 0);
}

void HAL_RGBLed::blinkRed(unsigned long periodMs) {
    unsigned long now = millis();
    if (now - _lastBlinkMs >= periodMs) {
        _lastBlinkMs = now;
        _blinkOn = !_blinkOn;
        setColor(_blinkOn ? 60 : 0, 0, 0);
    }
}
