/* analog_pwm_bridge.h
*
*  MIT License
*
*  Copyright (c) 2026 awawa-dev
*
*  Project homesite: https://github.com/awawa-dev/Hyperk
 */

#pragma once

#include <math.h>
#include "driver/ledc.h"
#include "led_bridge.h"
#include "volatile_state.h"

#if defined(CONFIG_IDF_TARGET_ESP32)
    // Direct duty register access for hardware duty dithering (classic ESP32:
    // duty[3:0] is a fractional part the LEDC peripheral dithers at PWM rate).
    #include "soc/ledc_struct.h"
    #define HYPERK_ANALOG_HW_DITHER 1
#endif

#ifndef HYPERK_ANALOG_PWM_FREQ_HZ
    #define HYPERK_ANALOG_PWM_FREQ_HZ 19531
#endif

#ifndef HYPERK_ANALOG_PWM_RESOLUTION_BITS
    #define HYPERK_ANALOG_PWM_RESOLUTION_BITS 12
#endif

#ifndef HYPERK_ANALOG_GPIO_R
    #define HYPERK_ANALOG_GPIO_R 2
#endif

#ifndef HYPERK_ANALOG_GPIO_G
    #define HYPERK_ANALOG_GPIO_G 4
#endif

#ifndef HYPERK_ANALOG_GPIO_B
    #define HYPERK_ANALOG_GPIO_B 12
#endif

#ifndef HYPERK_ANALOG_GPIO_WW
    #define HYPERK_ANALOG_GPIO_WW 32
#endif

#ifndef HYPERK_ANALOG_GPIO_CW
    #define HYPERK_ANALOG_GPIO_CW 33
#endif

struct analog_pwm_bridge : public led_bridge
{
    struct AnalogChannel {
        int gpio;
        ledc_channel_t channel;
    };

    static constexpr ledc_mode_t PWM_MODE = LEDC_HIGH_SPEED_MODE;
    static constexpr ledc_timer_t PWM_TIMER = LEDC_TIMER_0;
    uint32_t maxDuty = 4095;

    const AnalogChannel _channels[5] = {
        { HYPERK_ANALOG_GPIO_R,  LEDC_CHANNEL_0 },
        { HYPERK_ANALOG_GPIO_G,  LEDC_CHANNEL_1 },
        { HYPERK_ANALOG_GPIO_B,  LEDC_CHANNEL_2 },
        { HYPERK_ANALOG_GPIO_WW, LEDC_CHANNEL_3 },
        { HYPERK_ANALOG_GPIO_CW, LEDC_CHANNEL_4 }
    };

    uint16_t _totalLedsNumber = 1;
    bool _initialized = false;
    uint32_t _sumR = 0;
    uint32_t _sumG = 0;
    uint32_t _sumB = 0;
    uint32_t _sumWw = 0;
    uint32_t _sumCw = 0;
    uint16_t _sampleCount = 0;
    bool _linearFrame = false;
    AnalogColor::Channels displayed{}, from{}, goal{};
    uint32_t startedAt = 0, lastTick = 0;
    uint16_t duration = 0;
    bool standbyTransition = false, spread = false;
    bool hasLiveFrame = false, displayedLinear = false;
    bool retryDuty = false;

    bool supportsDoubleBuffering() override
    {
        return false;
    }

    int getLedsNumber() override
    {
        return _totalLedsNumber;
    }

    void clearAll() override
    {
        cancelFade();
        resetFrame();
        displayed = {};
        writeDisplayed();
    }

    bool canRender() override
    {
        return true;
    }

    int segmentSupported() override
    {
        return 0;
    }

    void executeRenderLed() override
    {
        if (_sampleCount == 0) {
            return;
        }
        // A mute can arrive between packets, before the manager handles it.
        if (Volatile::state.live && !Volatile::state.brightness) {
            clearAll();
            return;
        }

        const AnalogColor::Channels next{averageChannel(_sumR), averageChannel(_sumG),
            averageChannel(_sumB), averageChannel(_sumWw), averageChannel(_sumCw)};
        const bool live = _linearFrame && Volatile::state.live;
        displayedLinear = _linearFrame;
        const auto fade = Config::cfg.led.analog.fadeMs;
        const bool standby = _linearFrame && Volatile::state.fadingToStandby;
        if (standby || (live && hasLiveFrame && fade && Volatile::state.brightness)) {
            if (!standby) tick();
            from = displayed;
            goal = next;
            startedAt = lastTick = millis();
            duration = standby ? Config::cfg.led.standbyFadeMs : fade;
            standbyTransition = standby;
        } else {
            standbyTransition = false;
            duration = 0;
            displayed = next;
            writeDisplayed();
        }
        hasLiveFrame = live;
        resetFrame();
    }

    // Advance between packets in linear emitter space, without touching a
    // partially received frame or extending its network timeout.
    void tick()
    {
        if (standbyTransition ? !Volatile::state.fadingToStandby : !Volatile::state.live) {
            cancelFade();
        }
        if (!duration && !retryDuty) return;
        const uint32_t now = millis();
        if (lastTick == now) return;
        lastTick = now;
        if (!duration) {
            writeDisplayed();
            return;
        }
        const uint32_t t = std::min<uint32_t>(now - startedAt, duration);
        const auto interpolate = [&](uint16_t a, uint16_t b) -> uint16_t {
            return (a * (duration - t) + b * t + duration / 2) / duration;
        };
        displayed = {interpolate(from.r, goal.r), interpolate(from.g, goal.g), interpolate(from.b, goal.b),
                     interpolate(from.ww, goal.ww), interpolate(from.cw, goal.cw)};
        writeDisplayed();
        if (t == duration && !retryDuty) {
            duration = 0;
            if (standbyTransition) {
                Volatile::endStandbyFade();
                standbyTransition = false;
                Volatile::setRelay(Volatile::state.on);
            }
        }
    }

    void releaseDriverResources() override
    {
        cancelFade();
        retryDuty = false;
        if (!_initialized) {
            return;
        }

        for (const auto& channel : _channels) {
            waitForDuty(channel.channel);
            ledc_stop(PWM_MODE, channel.channel, 0);
        }

        resetFrame();
        _initialized = false;
    }

    bool configureTimer(bool precision)
    {
        ledc_timer_config_t timerConfig = {};
        timerConfig.speed_mode = PWM_MODE;
        const unsigned bits = precision ? 13 : HYPERK_ANALOG_PWM_RESOLUTION_BITS;
        const uint32_t range = (1UL << bits) - 1;
        if (_initialized && range == maxDuty && spread == Config::cfg.led.phaseSpread) return true;
        const auto previous = displayed;
        if (_initialized) {
            clearAll();
            for (const auto& channel : _channels)
                if (!waitForDuty(channel.channel)) return false;
        }
        timerConfig.duty_resolution = static_cast<ledc_timer_bit_t>(bits);
        timerConfig.timer_num = PWM_TIMER;
        timerConfig.freq_hz = precision ? 9765 : HYPERK_ANALOG_PWM_FREQ_HZ;
        timerConfig.clk_cfg = LEDC_AUTO_CLK;

        if (ledc_timer_config(&timerConfig) != ESP_OK) {
            Log::debug("Analog PWM: ledc_timer_config failed");
            return false;
        }
        maxDuty = range;
        spread = Config::cfg.led.phaseSpread;
        if (_initialized) {
            for (const auto& channel : _channels)
                ledc_set_duty_with_hpoint(PWM_MODE, channel.channel, 0, phase(channel.channel));
            if (Volatile::state.live) {
                displayed = previous;
                writeDisplayed();
            }
        }
        return true;
    }

    void initializeLedDriver(LedType, uint16_t cfgLedNumLeds, const std::vector<LedConfig::Segment>&,
                            uint8_t, uint8_t, uint8_t, uint8_t) override
    {
        releaseDriverResources();
        _totalLedsNumber = std::max<uint16_t>(cfgLedNumLeds, 1);
        const bool precision = Config::cfg.led.analogCalibrationEnabled && Config::cfg.led.analog.precision;
        if (!configureTimer(precision) && !(precision && configureTimer(false))) return;

        for (const auto& channel : _channels) {
            ledc_channel_config_t channelConfig = {};
            channelConfig.gpio_num = channel.gpio;
            channelConfig.speed_mode = PWM_MODE;
            channelConfig.channel = channel.channel;
            channelConfig.intr_type = LEDC_INTR_DISABLE;
            channelConfig.timer_sel = PWM_TIMER;
            channelConfig.duty = 0;
            channelConfig.hpoint = phase(channel.channel);
            channelConfig.flags.output_invert = 0;

            if (ledc_channel_config(&channelConfig) != ESP_OK) {
                Log::debug("Analog PWM: ledc_channel_config failed for GPIO ", channel.gpio);
                releaseDriverResources();
                return;
            }
        }

        _initialized = true;
    }

    void setLedRgb(int index, uint8_t r, uint8_t g, uint8_t b) override
    {
        setLedRgbcct(index, r, g, b, 0, 0);
    }

    void setLedRgbw(int index, uint8_t r, uint8_t g, uint8_t b, uint8_t w) override
    {
        setLedRgbcct(index, r, g, b, 0, w);
    }

    void setLedRgbcct(int index, uint8_t r, uint8_t g, uint8_t b, uint8_t ww, uint8_t cw) override
    {
        // 8-bit callers join the 16-bit pipeline at equivalent levels (v * 257).
        setLedRgbcct16(index, r * 257, g * 257, b * 257, ww * 257, cw * 257);
    }

    void setLedRgbcct16(int index, uint16_t r, uint16_t g, uint16_t b, uint16_t ww, uint16_t cw) override
    {
        if (index < 0 || index >= _totalLedsNumber) {
            return;
        }

        // A new frame starting at pixel zero supersedes any unfinished DDP
        // frame. Never average samples from a dropped frame into its successor.
        if (index == 0 && _sampleCount) resetFrame();
        _sumR += r;
        _sumG += g;
        _sumB += b;
        _sumWw += ww;
        _sumCw += cw;
        _sampleCount++;
    }

    void setLedRgbcctLinear16(int index, uint16_t r, uint16_t g, uint16_t b, uint16_t ww, uint16_t cw) override
    {
        setLedRgbcct16(index, r, g, b, ww, cw);
        _linearFrame = true;
    }

private:
    void cancelFade() { duration = 0; hasLiveFrame = false; standbyTransition = false; }

    uint32_t phase(ledc_channel_t channel) const {
        return spread ? (maxDuty + 1U) * unsigned(channel) / 5U : 0;
    }

    // ESP32 latches duty asynchronously. A stalled timer must never block
    // playback indefinitely or have its pending update overwritten.
    static bool waitForDuty(ledc_channel_t channel) {
        #if defined(HYPERK_ANALOG_HW_DITHER)
            auto& ch = LEDC.channel_group[int(PWM_MODE)].channel[int(channel)];
            const uint32_t start = micros();
            while (ch.conf1.duty_start) {
                if (uint32_t(micros() - start) >= 500U) return false;
            }
        #endif
        return true;
    }

    uint16_t averageChannel(uint32_t sum) const
    {
        if (_sampleCount == 0) {
            return 0;
        }
        return static_cast<uint16_t>((sum + (_sampleCount / 2)) / _sampleCount);
    }

    void resetFrame()
    {
        _sumR = 0;
        _sumG = 0;
        _sumB = 0;
        _sumWw = 0;
        _sumCw = 0;
        _sampleCount = 0;
        _linearFrame = false;
    }

    // LEDC accepts four fractional bits at either timer resolution.
    uint32_t dutyFrom16Bit(uint16_t value, float gamma) const
    {
        if (gamma == 1.0f) {
            if (maxDuty == 4095) return AnalogColor::duty12_4(value);
            return (uint64_t(value) * (maxDuty << 4) + 32767U) / 65535U;
        }
        if (value == 0) {
            return 0;
        }

        float n = value / 65535.0f;
        if (gamma > 1.001f || gamma < 0.999f) {
            n = powf(n, gamma);
        }
        return static_cast<uint32_t>(lroundf(n * static_cast<float>(maxDuty << 4)));
    }

    bool setDuty(ledc_channel_t channel, uint16_t value, float gamma, bool dither)
    {
        const uint32_t duty = dutyFrom16Bit(value, gamma);
        if (!waitForDuty(channel)) return false;

        #if defined(HYPERK_ANALOG_HW_DITHER)
            if (dither) {
                // Mirror IDF's static duty update (duty_num=1, duty_cycle=1,
                // duty_scale=0, duty_start), but keep the fractional bits the
                // driver API drops: duty[3:0] is hardware-dithered at PWM rate.
                auto& ch = LEDC.channel_group[static_cast<int>(PWM_MODE)].channel[static_cast<int>(channel)];
                ch.duty.duty = duty;
                ch.conf1.val = (1UL << 31) | (1UL << 30) | (1UL << 20) | (1UL << 10);
                return true;
            }
        #endif

        return ledc_set_duty(PWM_MODE, channel, (duty + 8) >> 4) == ESP_OK &&
               ledc_update_duty(PWM_MODE, channel) == ESP_OK;
    }

    void writeDisplayed()
    {
        if (!_initialized) {
            return;
        }

        const float gamma = displayedLinear ? 1.0f : Config::cfg.led.output.analogGamma;
        const bool dither = displayedLinear || Config::cfg.led.output.analogDither;
        const uint16_t values[] = {displayed.r, displayed.g, displayed.b, displayed.ww, displayed.cw};
        retryDuty = false;
        for (unsigned i = 0; i < 5; ++i) {
            if (!setDuty(_channels[i].channel, values[i], gamma, dither)) retryDuty = true;
        }
        if (retryDuty) lastTick = millis();
    }
};
