/* volatile_state.cpp
*
*  MIT License
*
*  Copyright (c) 2026 awawa-dev
*
*  Project homesite: https://github.com/awawa-dev/Hyperk
*
*  Permission is hereby granted, free of charge, to any person obtaining a copy
*  of this software and associated documentation files (the "Software"), to deal
*  in the Software without restriction, including without limitation the rights
*  to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
*  copies of the Software, and to permit persons to whom the Software is
*  furnished to do so, subject to the following conditions:
*
*  The above copyright notice and this permission notice shall be included in all
*  copies or substantial portions of the Software.

*  THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
*  IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
*  FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
*  AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
*  LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
*  OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
*  SOFTWARE.
*/
#include "volatile_state.h"
#include "config.h"

namespace Volatile{
    static VolatileState internalState;
    const VolatileState& state = internalState;

    bool updatedBrightness = false;
    bool updatedPowerOn = false;
    bool updatedStaticColor = false;

    void updateBrightness(uint8_t  brightness){
        internalState.fadingToStandby = false;
        internalState.brightness = brightness;
        updatedBrightness = true;
    };

    void updatePowerOn(bool on){
        if (on && internalState.live) return;
        internalState.on = on;
        updatedPowerOn = true;

        updateStreamTimeout(0);
    };

    void updateStaticColor(uint8_t red, uint8_t green, uint8_t blue){
        internalState.staticColor.red = red;
        internalState.staticColor.green = green;
        internalState.staticColor.blue = blue;
        updatedStaticColor = true;

        updateStreamTimeout(0);
    };

    void updateStreamTimeout(uint32_t timeout, uint32_t senderIp){
        internalState.fadingToStandby = false;
        internalState.senderIp = timeout ? senderIp : 0;
        internalState.streamTimeout = timeout;
        internalState.live = timeout != 0;
        if (internalState.live) {
            internalState.streamStartedAt = millis();
            setRelay(true);
        }
    };

    void endStandbyFade() {
        internalState.fadingToStandby = false;
    }

    void finishStream() {
        if (!internalState.live) return;
        const auto& led = Config::cfg.led;
        const bool standbyOn = !led.standbyOff && (led.r || led.g || led.b);

        updateBrightness(led.brightness);
        updateStaticColor(
            led.standbyOff ? 0 : led.r,
            led.standbyOff ? 0 : led.g,
            led.standbyOff ? 0 : led.b);
        updatePowerOn(standbyOn);

        internalState.fadingToStandby = led.type == LedType::ANALOG_RGBCCT &&
            led.analogCalibrationEnabled && led.standbyFadeMs != 0;
    }

    void checkStreamTimeout(){
        if (internalState.live && uint32_t(millis() - internalState.streamStartedAt) >= internalState.streamTimeout)
            finishStream();
    };

    bool clearUpdatedBrightnessState(){
        bool ret = updatedBrightness;
        updatedBrightness = false;
        return ret;
    };

    bool clearUpdatedPowerOnState(){
        bool ret = updatedPowerOn;
        updatedPowerOn = false;
        return ret;
    };

    bool clearUpdatedStaticColorState(){
        bool ret = updatedStaticColor;
        updatedStaticColor = false;
        return ret;
    };

    void setRelay(bool enable) {
        if (Config::cfg.led.relay.gpio < 0)
            return;

        if (internalState.relayEnabled != enable) {
            const auto enableState = (Config::cfg.led.relay.inverted) ? LOW : HIGH;
            const auto disableState = (Config::cfg.led.relay.inverted) ? HIGH : LOW;

            internalState.relayEnabled = enable;

            pinMode(Config::cfg.led.relay.gpio, OUTPUT);

            if (internalState.relayEnabled) {
                digitalWrite(Config::cfg.led.relay.gpio, enableState);
                delay(20);
                Log::debug("Power relay is enabled. GPIO: ", Config::cfg.led.relay.gpio, ", level: ", enableState, ((Config::cfg.led.relay.inverted) ? " (inverted)" : ""));
            }
            else {
                digitalWrite(Config::cfg.led.relay.gpio, disableState);
                Log::debug("Power relay is disabled. GPIO: ", Config::cfg.led.relay.gpio, ", level: ", disableState, ((Config::cfg.led.relay.inverted) ? " (inverted)" : ""));
            }
        }
    }
}

