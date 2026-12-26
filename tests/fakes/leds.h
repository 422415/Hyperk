#pragma once
#include "analog_color.h"
namespace Leds {
    void applyLedConfig();
    void testAnalogLinear(const AnalogColor::Channels& channels, bool precision);
}
