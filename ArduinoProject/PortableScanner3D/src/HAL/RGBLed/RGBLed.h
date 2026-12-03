/**
 * @file RGBLed.h
 * @brief HAL for the ESP32-S3-DevKitC-1's onboard addressable RGB LED
 *        (WS2812 on GPIO48), used as the calibration-procedure UI:
 *        yellow = moving, red = too close to an existing position,
 *        green = stable and ready, fast-blinking red = sampling.
 *
 * Uses the arduino-esp32 core's built-in neopixelWrite() helper - no
 * external library (Adafruit_NeoPixel/FastLED) required.
 */

#pragma once
#include <stdint.h>

class HAL_RGBLed {
public:
    /** @param pin  Data pin for the onboard WS2812 (GPIO48 on ESP32-S3-DevKitC-1). */
    void begin(int pin = 48);

    void setColor(uint8_t r, uint8_t g, uint8_t b);
    void off();

    void yellow();  ///< Moving / not yet stable.
    void red();     ///< Stable, but too close to an existing kept position.
    void green();   ///< Stable and far enough from existing positions - ready.

    /**
     * @brief Non-blocking fast red blink while a measurement (countdown +
     *        sampling window) is in progress. Call every loop iteration
     *        while sampling; toggles on/off based on millis().
     */
    void blinkRed(unsigned long periodMs = 120);

private:
    int _pin = 48;
    bool _blinkOn = false;
    unsigned long _lastBlinkMs = 0;
};
