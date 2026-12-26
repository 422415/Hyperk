#pragma once
#include <cstdint>
struct TestChannel {
    struct { uint32_t duty; } duty;
    struct { uint32_t val; } conf1;
};
struct TestLedc { struct { TestChannel channel[5]; } channel_group[1]; };
inline TestLedc LEDC{};
