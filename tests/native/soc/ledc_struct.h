#pragma once
#include <cstdint>
#include <cstdlib>
#include "Arduino.h"
inline uint32_t pendingMicros = 103;
struct PendingDuty {
    uint32_t since = 0;
    bool pending = false;
    operator bool() {
        if (uint32_t(nowUs - since) >= pendingMicros) pending = false;
        return pending;
    }
};
struct TestConfig1 {
    PendingDuty duty_start;
    struct Register {
        PendingDuty* bit;
        void operator=(uint32_t n) {
            if (*bit) std::abort();
            *bit = {nowUs, bool(n >> 31)};
        }
    } val{&duty_start};
};
struct TestChannel {
    struct { uint32_t duty; } duty;
    TestConfig1 conf1;
};
struct TestLedc { struct { TestChannel channel[5]; } channel_group[1]; };
inline TestLedc LEDC{};
