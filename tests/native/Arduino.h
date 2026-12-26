#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>
using String = std::string;
using std::min;
using std::max;
#define APP_NAME "Hyperk"
#define APP_VERSION "test"
constexpr int OUTPUT = 1, HIGH = 1, LOW = 0;
inline uint32_t nowMs = 0;
inline uint32_t millis() { return nowMs; }
inline uint32_t nowUs = 0;
inline uint32_t micros() { return ++nowUs; }
inline int relayWrites = 0;
inline void digitalWrite(int, int) { ++relayWrites; }
inline void pinMode(int, int) {}
inline void delay(int) {}
template<class T, class U>
T constrain(T v, U low, U high) { return std::clamp(v, T(low), T(high)); }
