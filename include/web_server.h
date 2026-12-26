// File: include/web_server.h

#pragma once
#include <ESPAsyncWebServer.h>

void setupWebServer(AsyncWebServer& server);
bool authorizeSettings(AsyncWebServerRequest* request, bool challenge = true);
String templateProcessor(const String& var);
