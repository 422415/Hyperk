/* manager.cpp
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

#include <Arduino.h>
#include "utils.h"
#include "config.h"
#include "leds.h"
#include "manager.h"
#include "mdns_service.h"
#include "volatile_state.h"
#include "analog_demo.h"
#include "analog_calibration.h"

Stats stats;

namespace
{
    bool _pendingApplyConfig = false;
    int demoCommand = -1;
    uint16_t demoPeriod = 0;
    struct {
        bool active = false, pending = false, corrected = false;
        uint32_t started = 0;
        uint8_t r, g, b, w, ww, cw;
        LedConfig::OutputCorrection output;
    } test;
    volatile bool _pendingReboot = false;
    uint32_t _rebootTime = 0;
}

void managerScheduleApplyConfig()
{
    _pendingApplyConfig = true;
}

bool managerColorTestActive() { return test.active; }

void managerTestColor(uint8_t r, uint8_t g, uint8_t b, uint8_t w, uint8_t ww, uint8_t cw,
                      const LedConfig::OutputCorrection* output) {
    test = {true, true, output != nullptr, millis(), r,g,b,w,ww,cw,
            output ? *output : LedConfig::OutputCorrection{}};
}

void managerScheduleDemo(uint8_t mode, uint16_t periodMs) {
    demoCommand = mode;
    demoPeriod = periodMs;
}

bool managerRebootPending() { return _pendingReboot; }

void managerScheduleReboot(uint32_t delay_ms)
{
    _rebootTime = millis() + delay_ms;
    _pendingReboot = true;

    Log::debug("--- REBOOT SCHEDULED ---");
    Log::debug("Current millis: ", millis());
    Log::debug("Reboot target : ", _rebootTime);
}

void managerLoop()
{
    if (demoCommand >= 0) {
        if (demoCommand && !AnalogCalibration::active()) AnalogDemo::start(uint8_t(demoCommand), demoPeriod);
        else AnalogDemo::stop();
        demoCommand = -1;
    }
    if (AnalogCalibration::active() || AnalogDemo::active() || _pendingApplyConfig) test.active = false;
    if (test.active && uint32_t(millis() - test.started) >= 15000U) {
        test.active = false;
        _pendingApplyConfig = true;
    }
    if (test.active && test.pending) {
        test.pending = false;
        Volatile::updateStreamTimeout(0);
        if (test.corrected) Leds::testCorrectedColor(test.r,test.g,test.b,test.w,test.output,test.ww,test.cw);
        else Leds::testRawColor(test.r,test.g,test.b,test.w,test.ww,test.cw);
    }
    if (_pendingApplyConfig && !_pendingReboot && !AnalogCalibration::active()) {
        _pendingApplyConfig = false;
        if (!AnalogCalibration::restoring()) Leds::applyLedConfig();
    }
    AnalogCalibration::loop();
    if (!AnalogCalibration::active()) {
        Volatile::checkStreamTimeout();
        AnalogDemo::loop();
    }

    if (AnalogDemo::active() || AnalogCalibration::active() || test.active)
    {
        Leds::checkDelayedRender();
    }
    else
    {
        Leds::synchronizeLedsToVolatileStateBeforeDelayedRender();
        Leds::checkDelayedRender();
    }

    if (_pendingReboot)
    {
        if (int32_t(millis() - _rebootTime) >= 0) {
            rebootDevice();
        }
        else {
            Mdns::endMDNS();
        }
    }

    uint32_t currentTag = millis() / 1000;   
    if (currentTag != stats.currentTag) 
    {
        stats.lastIntervalRenderedFrames = stats.renderedFrames;
        stats.lastIntervalSkippedFrames = stats.skippedFrames;
        stats.renderedFrames = 0;
        stats.skippedFrames = 0;
        stats.currentTag = currentTag;
    }
}
