// File: include/config.h
#pragma once
#include <Arduino.h>

struct VolatileState {
    bool     on = false;
    bool     live = false;
    bool     relayEnabled = false;
    struct StaticColor
    {
        uint8_t  red = 0, green = 0, blue = 0;
    } staticColor;
    uint8_t  effect     = 0;
    uint8_t  brightness = 255;
    uint32_t streamStartedAt = 0;
    uint32_t streamTimeout = 0;
    uint32_t senderIp = 0;
    bool fadingToStandby = false;
};

namespace Volatile{
    extern const VolatileState& state;

    static constexpr uint32_t defaultStreamTimeout = 6500;

    void updateBrightness(uint8_t  brightness);
    void updatePowerOn(bool on);
    void updateStaticColor(uint8_t red, uint8_t green, uint8_t blue);
    void updateStreamTimeout(uint32_t timeout = defaultStreamTimeout, uint32_t senderIp = 0);
    void finishStream();
    void endStandbyFade();

    void checkStreamTimeout();

    bool clearUpdatedBrightnessState();
    bool clearUpdatedPowerOnState();
    bool clearUpdatedStaticColorState();

    void setRelay(bool enable);
};
