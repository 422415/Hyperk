// File: include/ota.h

#pragma once

#include <ESPAsyncWebServer.h>

void otaUpdateHandler(AsyncWebServer &server);
bool otaBusy();
bool otaPending();
void otaCheckBoot(bool unreadableSettings);
void otaCheckLoop(bool waitingForNetwork);
bool otaConfirmRunning();
void otaRollback();
const char* otaStatus();
