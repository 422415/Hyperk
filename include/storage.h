// File: include/storage.h

#pragma once
#include "config.h"

namespace Storage {
    bool begin();
    bool loadConfig(AppConfig& cfg);
    bool saveConfig(const AppConfig& cfg);
    bool factoryReset();
};
