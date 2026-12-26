#pragma once
#include <Arduino.h>
constexpr int U_FLASH=0;
struct Updater {
    bool refuse=false, running=false, failWrite=false, failEnd=false;
    size_t remaining=0;
    int installs=0;
    void abort() { running=false; }
    bool isRunning() const { return running; }
    bool begin(size_t n,int) {
        if (running || refuse) return false;
        remaining=n;
        running=true;
        return true;
    }
    size_t write(uint8_t*,size_t n) {
        if (!running || n>remaining || failWrite) return 0;
        remaining-=n;
        return n;
    }
    bool end() {
        if (!running || remaining || failEnd) return false;
        ++installs;
        running=false;
        return true;
    }
};
inline Updater Update;
