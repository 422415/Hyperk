#pragma once
#include <cstdlib>

// Use the real hybrid dispatcher and analog path. An analog-only playback
// session must never tear down an inactive digital strip.
template<bool DoubleBuffer>
struct multi_esp32_led_strip_bridge : public analog_pwm_bridge {
    void releaseDriverResources() override { std::abort(); }
};
