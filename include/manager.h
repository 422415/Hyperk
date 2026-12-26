// File: include/manager.h

#pragma once
#include "config.h"

struct Stats{
    volatile uint16_t renderedFrames = 0;
    volatile uint16_t skippedFrames = 0;
    uint32_t currentTag = 0;
    uint16_t lastIntervalRenderedFrames = 0;
    uint16_t lastIntervalSkippedFrames = 0;
    uint32_t reconnects = 0;
};

extern Stats stats;

void managerScheduleApplyConfig();
void managerTestColor(uint8_t r, uint8_t g, uint8_t b, uint8_t w, uint8_t ww, uint8_t cw,
                      const LedConfig::OutputCorrection* output = nullptr);
bool managerColorTestActive();
void managerScheduleDemo(uint8_t mode, uint16_t periodMs);
void managerScheduleReboot(uint32_t delay_ms);
bool managerRebootPending();
void managerLoop();
