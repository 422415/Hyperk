/* web_server.cpp
*
*  MIT License
*
*  Copyright (c) 2026 awawa-dev
*
*  Project homesite: https://github.com/awawa-dev/Hyperk
*
*  Permission is hereby granted, free of charge, to any person obtaining a copy
*  of this software and associated documentation files (the "Software"), to deal
*  in the Software without restriction, including without limitation the rights
*  to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
*  copies of the Software, and to permit persons to whom the Software is
*  furnished to do so, subject to the following conditions:
*
*  The above copyright notice and this permission notice shall be included in all
*  copies or substantial portions of the Software.

*  THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
*  IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
*  FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
*  AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
*  LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
*  OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
*  SOFTWARE.
*/

#include <Arduino.h>
#include <LittleFS.h>
#if defined(ESP8266)
    #include <ESP8266WiFi.h>
#else
    #include <WiFi.h>
#endif

#if defined(ARDUINO_ARCH_ESP32) && defined(WEBSERVER_USE_ETHERNET)
    #include <ETH.h>
#endif

#include "web_server.h"
#include "main.h"
#include "config.h"
#include "utils.h"
#include "leds.h"
#include "manager.h"
#include "storage.h"
#include "mdns_service.h"
#include "web_resources.h"
#include "uni_json_api.h"
#include "ota.h"
#include "analog_demo.h"
#include "analog_calibration.h"
#include "analog_profile.h"
#include <cstdlib>
#include <WebAuthentication.h>
#include "volatile_state.h"

namespace {
    constexpr auto mime_application_json = "application/json";
    constexpr auto mime_text_html = "text/html";
    constexpr auto mime_text_plain = "text/plain";
}

void setupStaticHandlers(AsyncWebServer& server);

namespace {
    bool saveSettings(AsyncWebServerRequest* request, const AppConfig& cfg) {
        if (otaBusy()) {
            request->send(409, mime_text_plain, "Update or restart in progress. Try again after startup.");
            return false;
        }
        if (Config::saveConfig(cfg)) return true;
        request->send(500, mime_text_plain, "Could not save settings. Check Storage on the Stats page. Back up old data before initializing unreadable storage with Factory Reset.");
        return false;
    }

    bool restartAfterSave(AsyncWebServerRequest* request, uint32_t delayMs) {
        if (!otaConfirmRunning()) {
            request->send(500, mime_text_plain, "Saved, but firmware confirmation failed. Restart cancelled. Check Stats.");
            return false;
        }
        managerScheduleReboot(delayMs);
        return true;
    }

    bool readCalibrationNumber(AsyncWebServerRequest* request, const char* name,
                               float& value, float maximum = 1.0f) {
        if (!request->hasParam(name, true)) return false;
        const String raw = request->getParam(name, true)->value();
        char* end = nullptr;
        value = std::strtof(raw.c_str(), &end);
        return end != raw.c_str() && *end == '\0' && std::isfinite(value) && value >= 0 && value <= maximum;
    }
}

bool authorizeSettings(AsyncWebServerRequest* request, bool challenge) {
    const auto& hash = Config::cfg.adminDigest;
    if (!hash.length() || (request->authType() == AsyncAuthType::AUTH_DIGEST &&
        request->authenticate("admin", hash.c_str(), "Hyperk", true))) {
        // Ignore automatic captive portal probes, Wi-Fi scans and Stats polling.
        if (isAPMode() && (request->method() == HTTP_POST || request->url() == "/api/get_current_config" ||
                           request->url().endsWith(".html"))) noteSetupActivity();
        return true;
    }
    if (challenge) request->requestAuthentication("Hyperk");
    return false;
}

void setupWebServer(AsyncWebServer& server) {
    otaUpdateHandler(server);

    server.on("/api/analog_calibration", HTTP_GET, [](AsyncWebServerRequest* request) {
        const std::lock_guard<std::mutex> lock(Config::stateMutex);
        if (!authorizeSettings(request)) return;
        JsonDocument doc;
        doc["deviceName"] = Config::cfg.deviceName;
        doc["version"] = APP_VERSION;
        doc["supported"] = Config::cfg.led.type == LedType::ANALOG_RGBCCT;
        doc["enabled"] = Config::cfg.led.analogCalibrationEnabled;
        doc["previewActive"] = AnalogCalibration::active();
        AnalogColor::writeProfile(doc["profile"].to<JsonObject>(), Config::cfg.led.analog);
        auto* response = request->beginResponseStream(mime_application_json);
        serializeJson(doc, *response);
        request->send(response);
    });

    server.on("/api/analog_calibration", HTTP_POST, [](AsyncWebServerRequest* request) {
        const std::lock_guard<std::mutex> lock(Config::stateMutex);
        if (!authorizeSettings(request)) return;
        if (!request->hasParam("action", true)) {
            request->send(400, mime_text_plain, "Missing calibration action"); return;
        }
        const String action = request->getParam("action", true)->value();
        if (action == "stop") {
            AnalogCalibration::stop();
            request->send(200, mime_application_json, "{\"status\":\"stopped\"}"); return;
        }
        if (Config::cfg.led.type != LedType::ANALOG_RGBCCT) {
            request->send(409, mime_text_plain, "Select Analog RGBCCT in LED Hardware first"); return;
        }
        if (action == "legacy") {
            AppConfig cfg = Config::cfg;
            cfg.led.analogCalibrationEnabled = false;
            if (!saveSettings(request, cfg)) return;
            AnalogCalibration::stop();
            managerScheduleApplyConfig();
            request->send(200, mime_application_json, "{}");
            return;
        }
        if (action != "preview" && action != "save") {
            request->send(400, mime_text_plain, "Unknown calibration action"); return;
        }
        AnalogColor::Profile p = Config::cfg.led.analog;
        if (request->hasParam("profile", true)) {
            JsonDocument data;
            if (deserializeJson(data, request->getParam("profile", true)->value()) ||
                !AnalogColor::readProfile(data.as<JsonObjectConst>(), p)) {
                request->send(400, mime_text_plain, "Invalid calibration values"); return;
            }
        } else if (!readCalibrationNumber(request, "red", p.red) ||
            !readCalibrationNumber(request, "green", p.green) ||
            !readCalibrationNumber(request, "blue", p.blue) ||
            !readCalibrationNumber(request, "whiteLevel", p.whiteLevel) ||
            !readCalibrationNumber(request, "warmFraction", p.warmFraction) ||
            !readCalibrationNumber(request, "whiteMix", p.whiteMix)) {
            request->send(400, mime_text_plain, "All six calibration values must be between 0 and 1"); return;
        }
        if (action == "save") {
            AppConfig cfg = Config::cfg;
            cfg.led.analog = p;
            cfg.led.analogCalibrationEnabled = true;
            if (!saveSettings(request, cfg)) return;
            AnalogCalibration::stop();
            managerScheduleApplyConfig();
            request->send(200, mime_application_json, "{\"status\":\"saved\"}"); return;
        }
        float pattern, level, r, g, b;
        if (!readCalibrationNumber(request, "pattern", pattern, 11) || pattern != std::floor(pattern) ||
            !readCalibrationNumber(request, "level", level) ||
            !readCalibrationNumber(request, "r", r, 65535) ||
            !readCalibrationNumber(request, "g", g, 65535) ||
            !readCalibrationNumber(request, "b", b, 65535)) {
            request->send(400, mime_text_plain, "Invalid preview pattern, brightness, or RGB value"); return;
        }
        AnalogCalibration::preview(p, static_cast<uint8_t>(pattern), level,
                                   static_cast<uint16_t>(r), static_cast<uint16_t>(g), static_cast<uint16_t>(b));
        request->send(200, mime_application_json, "{\"status\":\"preview\"}");
    });
    
    if (isAPMode()){
        server.on("/fwlink", HTTP_GET, [](AsyncWebServerRequest *request){ request->redirect("/"); });
        server.on("/check_generate_204", HTTP_GET, [](AsyncWebServerRequest *request){ request->redirect("/"); });
        server.on("/generate_204", HTTP_ANY, [](AsyncWebServerRequest *request){ request->redirect("/"); });
    } else {
        setupUniApiJsonHandler(server);
    }

    // Scan WiFi
    server.on("/api/wifi_scan", HTTP_GET, [](AsyncWebServerRequest *request) {
        const std::lock_guard<std::mutex> lock(Config::stateMutex);
        if (!authorizeSettings(request)) return;
        if (!isAPMode())
        {
            request->send(202, mime_application_json, "{\"status\":\"unsupported\"}");
            return;
        }

        int n = WiFi.scanComplete();
        Log::debug("[WiFi Scan] Status: ", n);

        if (n == -1) { // scan in progress
            Log::debug("[WiFi Scan] Still scanning...");
            request->send(202, mime_application_json, "{\"status\":\"scanning\"}");
        } 
        else if (n == -2 || (n == 0)) { // restart scan
            Log::debug("[WiFi Scan] Starting new async scan...");
            WiFi.scanNetworks(true); 
            request->send(202, mime_application_json, "{\"status\":\"started\"}");
        } 
        else if (n > 0) { // scan is completed
            Log::debug("[WiFi Scan] Found ", n, " networks. Sending to client.");
            
            AsyncResponseStream *response = request->beginResponseStream(mime_application_json);
            JsonDocument doc;
            JsonArray array = doc.to<JsonArray>();
            
            for (int i = 0; i < n; ++i) {
                String ssid = WiFi.SSID(i);
                if (ssid.length() > 0) {
                    JsonObject net = array.add<JsonObject>();
                    net["ssid"] = ssid;
                    net["rssi"] = WiFi.RSSI(i);
                }
            }
            
            serializeJson(doc, *response);
            request->send(response);
            
            WiFi.scanDelete(); 
        }
        else {
            request->send(202, mime_application_json, "{\"status\":\"no_networks\"}");
        }
    });

    // Save WiFi
    server.on("/save_wifi", HTTP_POST, [](AsyncWebServerRequest *request) {
        const std::lock_guard<std::mutex> lock(Config::stateMutex);
        if (!authorizeSettings(request)) return;
        if (request->hasParam("ssid", true) && request->hasParam("pass", true)) {
            if (!isAPMode())
            {
                request->send(200, mime_text_html,"Unsupported");
                return;
            }

            AppConfig cfg = Config::cfg;

            cfg.wifi.ssid = request->getParam("ssid", true)->value();
            cfg.wifi.ssid.trim();
            if (cfg.wifi.ssid == "CUSTOM") {
                if (request->hasParam("ssid_custom", true)) {
                    cfg.wifi.ssid = request->getParam("ssid_custom", true)->value();
                    cfg.wifi.ssid.trim();
                } else {
                    cfg.wifi.ssid = "";
                }
            }
            cfg.wifi.password = request->getParam("pass", true)->value();
            if (!saveSettings(request, cfg)) return;
            if (!restartAfterSave(request, 1000)) return;
            
            AsyncWebServerResponse *response = request->beginResponse(200, mime_text_html, 
                "<html><head><meta name='viewport' content='width=device-width, initial-scale=1'></head>"
                "<body style='background:#111;color:#fff;font-family:sans-serif;text-align:center;padding:10vh 15px;line-height:1.6;font-size:1.1rem;'>"
                "<h2>WiFi Saved</h2>"
                "<p>Reconnect to the saved Wi-Fi network. Open the controller’s local name or look up its address on the router.</p>"
                "<p style='color:#666;margin-top:40px;font-size:0.85rem;'>"
                "If connection fails, device will <b>switch back to WiFi AP</b> after about 35s.</p>"
                "</body></html>");

            response->addHeader(F("Connection"), F("close"));
            request->send(response);
            Log::debug("WiFi Config saved. Rebooting in 1s...");
        }
    });


    server.on("/api/analog_demo", HTTP_GET, [](AsyncWebServerRequest *request) {
        const std::lock_guard<std::mutex> lock(Config::stateMutex);
        if (!authorizeSettings(request)) return;
        AsyncResponseStream *response = request->beginResponseStream(mime_application_json);
        JsonDocument doc;
        doc["supported"] = Config::cfg.led.type == LedType::ANALOG_RGBCCT;
        doc["active"] = AnalogDemo::active();
        doc["mode"] = AnalogDemo::getMode();
        doc["periodMs"] = AnalogDemo::getPeriodMs();
        serializeJson(doc, *response);
        request->send(response);
    });

    server.on("/api/analog_demo", HTTP_POST, [](AsyncWebServerRequest *request) {
        const std::lock_guard<std::mutex> lock(Config::stateMutex);
        if (!authorizeSettings(request)) return;
        if (AnalogCalibration::active()) {
            request->send(409, mime_text_plain, "Stop the calibration preview first"); return;
        }
        if (Config::cfg.led.type != LedType::ANALOG_RGBCCT) {
            request->send(400, mime_application_json, "{\"status\":\"unsupported\"}");
            return;
        }

        const int mode = request->hasParam("mode", true) ? request->getParam("mode", true)->value().toInt() : 1;
        const int periodMs = request->hasParam("periodMs", true) ? request->getParam("periodMs", true)->value().toInt() : 3000;
        managerScheduleDemo(static_cast<uint8_t>(constrain(mode, 1, 4)), static_cast<uint16_t>(constrain(periodMs, 500, 12000)));
        request->send(200, mime_application_json, "{\"status\":\"ok\"}");
    });

    server.on("/api/analog_demo_stop", HTTP_POST, [](AsyncWebServerRequest *request) {
        const std::lock_guard<std::mutex> lock(Config::stateMutex);
        if (!authorizeSettings(request)) return;
        managerScheduleDemo(0, 0);
        request->send(200, mime_application_json, "{\"status\":\"ok\"}");
    });
    server.on("/api/factory_reset", HTTP_POST, [](AsyncWebServerRequest *request) {
        const std::lock_guard<std::mutex> lock(Config::stateMutex);
        if (!authorizeSettings(request)) return;
        if (otaBusy()) {
            request->send(409, mime_text_plain, "Update or restart in progress.");
            return;
        }
        if (!Storage::factoryReset()) {
            request->send(500, mime_application_json, "{\"status\":\"error\"}");
            return;
        }

        if (!restartAfterSave(request, 1000)) return;
        request->send(200, mime_application_json, "{\"status\":\"reboot\"}");
    });

    // Save settings
    server.on("/save_config", HTTP_POST, [](AsyncWebServerRequest *request) {
        const std::lock_guard<std::mutex> lock(Config::stateMutex);
        if (!authorizeSettings(request)) return;
        if (AnalogCalibration::active()) {
            request->send(409, mime_text_plain, "Stop the calibration preview before changing settings"); return;
        }
        AppConfig cfg = Config::cfg;
        bool needsRestart = false;
        
        if (request->hasParam("reset_wifi", true)) {
            String ssid = request->getParam("reset_wifi", true)->value();

            if (cfg.wifi.ssid.equalsIgnoreCase(ssid)) {
                cfg.wifi.ssid = "";
                cfg.wifi.password = "";
                if (!saveSettings(request, cfg)) return;
                if (!restartAfterSave(request, 1000)) return;
                request->send(200, mime_application_json, "{\"status\":\"reboot\"}");
            } else {
                request->send(403, mime_application_json, "{\"status\":\"error\"}");
            }

            return;
        }

        auto flag = [&](const char* key, bool previous) {
            if (!request->hasParam(key, true)) return previous;
            const auto& value = request->getParam(key, true)->value();
            return value == "on" || value == "1" || value == "true";
        };
        if (request->hasParam("type", true)) {
            const String raw = request->getParam("type", true)->value();
            if (raw.length() != 1 || raw[0] < '0' || raw[0] > '3') {
                request->send(400, mime_text_plain, "Invalid LED type");
                return;
            }
            uint8_t t = raw[0] - '0';
            if (t != (uint8_t)cfg.led.type)
            {
                if (Leds::restartRequired()){
                    needsRestart = true;
                }

                cfg.led.type = (LedType)t;
            }
        }
        if (request->hasParam("rgbwOrder", true)) {
            uint8_t order = request->getParam("rgbwOrder", true)->value().toInt();
            if (order != (uint8_t)cfg.led.rgbwOrder)
            {
                if (Leds::restartRequired()){
                    needsRestart = true;
                }

                cfg.led.rgbwOrder = static_cast<LedConfig::RgbwOrder>(order);
            }
        }
        if (request->hasParam("segments", true)) {
            if (cfg.led.deserializeSegments(request->getParam("segments", true)->value()))
            {
                if (Leds::restartRequired()){
                    needsRestart = true;
                }
            }
        }
        if (request->hasParam("numLeds", true)) {
            const int n = request->getParam("numLeds", true)->value().toInt();
            const int minLeds = (cfg.led.type == LedType::ANALOG_RGBCCT) ? 0 : 1;
            if (n >= minLeds && n <= MAX_LEDS && static_cast<uint16_t>(n) != cfg.led.numLeds)
            {
                if (Leds::restartRequired()){
                    needsRestart = true;
                }
                                
                cfg.led.numLeds = static_cast<uint16_t>(n);
            }
        }
        if (request->hasParam("relay-gpio", true) || request->hasParam("relay-inverted", true)) {
            int8_t relGpio = request->hasParam("relay-gpio", true)
                ? static_cast<int8_t>(request->getParam("relay-gpio", true)->value().toInt()) : cfg.led.relay.gpio;
            bool inv = flag("relay-inverted", cfg.led.relay.inverted);
            if ( relGpio != cfg.led.relay.gpio || inv != cfg.led.relay.inverted)
            {
                needsRestart = true;
                cfg.led.relay.gpio = relGpio;
                cfg.led.relay.inverted = inv;
                Log::debug("Set relay-gpio to: ", cfg.led.relay.gpio, ", inverted: ", cfg.led.relay.inverted);
            }
        }

        // live updates
        if (request->hasParam("brightness", true)) cfg.led.brightness = constrain(request->getParam("brightness", true)->value().toInt(), 1, 255);
        if (request->hasParam("r", true)) cfg.led.r = constrain(request->getParam("r", true)->value().toInt(), 0, 255);
        if (request->hasParam("g", true)) cfg.led.g = constrain(request->getParam("g", true)->value().toInt(), 0, 255);
        if (request->hasParam("b", true)) cfg.led.b = constrain(request->getParam("b", true)->value().toInt(), 0, 255);
        cfg.led.standbyOff = flag("standbyOff", cfg.led.standbyOff);
        cfg.led.senderLock = flag("senderLock", cfg.led.senderLock);
        cfg.led.phaseSpread = flag("phaseSpread", cfg.led.phaseSpread);
        cfg.networkRollback = flag("networkRollback", cfg.networkRollback);
        if (request->hasParam("standbyFadeMs", true)) {
            float ms;
            if (!readCalibrationNumber(request, "standbyFadeMs", ms, 5000) || std::floor(ms) != ms) {
                request->send(400, mime_text_plain, "Standby fade must be 0 to 5000 ms");
                return;
            }
            cfg.led.standbyFadeMs = uint16_t(ms);
        }
        if (flag("removePassword", false)) cfg.adminDigest = "";
        if (request->hasParam("adminPassword", true)) {
            const auto& secret = request->getParam("adminPassword", true)->value();
            if (secret.length()) {
                if (secret.length() < 12 || secret.length() > 96) {
                    request->send(400, mime_text_plain, "Choose a password of 12 to 96 bytes");
                    return;
                }
                cfg.adminDigest = generateDigestHash("admin", secret.c_str(), "Hyperk");
                if (cfg.adminDigest.length() != 32) {
                    request->send(500, mime_text_plain, "Could not store password");
                    return;
                }
            }
        }
        if (request->hasParam("addonBrightness", true))
            cfg.led.addonBrightness = request->getParam("addonBrightness", true)->value() == "1";
        if (request->hasParam("effect", true)) cfg.led.effect = request->getParam("effect", true)->value().toInt();

        if (request->hasParam("calGain", true)) cfg.led.calibration.gain = constrain(request->getParam("calGain", true)->value().toInt(), 0, 255);
        if (request->hasParam("calRed", true)) cfg.led.calibration.red = constrain(request->getParam("calRed", true)->value().toInt(), 0, 255);
        if (request->hasParam("calGreen", true)) cfg.led.calibration.green = constrain(request->getParam("calGreen", true)->value().toInt(), 0, 255);
        if (request->hasParam("calBlue", true)) cfg.led.calibration.blue = constrain(request->getParam("calBlue", true)->value().toInt(), 0, 255);

        if (request->hasParam("outputRed", true)) cfg.led.output.red = constrain(request->getParam("outputRed", true)->value().toInt(), 0, 255);
        if (request->hasParam("outputGreen", true)) cfg.led.output.green = constrain(request->getParam("outputGreen", true)->value().toInt(), 0, 255);
        if (request->hasParam("outputBlue", true)) cfg.led.output.blue = constrain(request->getParam("outputBlue", true)->value().toInt(), 0, 255);
        if (request->hasParam("outputWhite", true)) cfg.led.output.white = constrain(request->getParam("outputWhite", true)->value().toInt(), 0, 255);
        if (request->hasParam("outputRedToGreen", true)) cfg.led.output.redToGreen = constrain(request->getParam("outputRedToGreen", true)->value().toInt(), 0, 255);
        if (request->hasParam("outputRedToBlue", true)) cfg.led.output.redToBlue = constrain(request->getParam("outputRedToBlue", true)->value().toInt(), 0, 255);
        if (request->hasParam("outputGreenToRed", true)) cfg.led.output.greenToRed = constrain(request->getParam("outputGreenToRed", true)->value().toInt(), 0, 255);
        if (request->hasParam("outputGreenToBlue", true)) cfg.led.output.greenToBlue = constrain(request->getParam("outputGreenToBlue", true)->value().toInt(), 0, 255);
        if (request->hasParam("outputBlueToRed", true)) cfg.led.output.blueToRed = constrain(request->getParam("outputBlueToRed", true)->value().toInt(), 0, 255);
        if (request->hasParam("outputBlueToGreen", true)) cfg.led.output.blueToGreen = constrain(request->getParam("outputBlueToGreen", true)->value().toInt(), 0, 255);
        if (request->hasParam("outputWarmWhite", true)) cfg.led.output.warmWhite = constrain(request->getParam("outputWarmWhite", true)->value().toInt(), 0, 255);
        if (request->hasParam("outputColdWhite", true)) cfg.led.output.coldWhite = constrain(request->getParam("outputColdWhite", true)->value().toInt(), 0, 255);
        if (request->hasParam("cctNeutralThreshold", true)) cfg.led.output.cctNeutralThreshold = constrain(request->getParam("cctNeutralThreshold", true)->value().toInt(), 0, 255);
        if (request->hasParam("cctNeutralFeather", true)) cfg.led.output.cctNeutralFeather = constrain(request->getParam("cctNeutralFeather", true)->value().toInt(), 0, 255);
        if (request->hasParam("cctWarmKelvin", true)) cfg.led.output.cctWarmKelvin = constrain(request->getParam("cctWarmKelvin", true)->value().toInt(), 1000, 10000);
        if (request->hasParam("cctColdKelvin", true)) cfg.led.output.cctColdKelvin = constrain(request->getParam("cctColdKelvin", true)->value().toInt(), 1000, 10000);
        if (request->hasParam("cctTargetKelvin", true)) cfg.led.output.cctTargetKelvin = constrain(request->getParam("cctTargetKelvin", true)->value().toInt(), 1000, 10000);
        cfg.led.output.rgbToWhite = flag("rgbToWhiteConversion", cfg.led.output.rgbToWhite);
        if (request->hasParam("analogGamma", true)) cfg.led.output.analogGamma = constrain(request->getParam("analogGamma", true)->value().toFloat(), 1.0f, 3.0f);
        cfg.led.output.analogDither = flag("analogDither", cfg.led.output.analogDither);

        const bool standaloneApMode = isAPMode();

        if (request->hasParam("deviceName", true)) {
            auto rawValue = request->getParam("deviceName", true)->value();
            rawValue.trim();
            const auto safeVal = Mdns::sanitizeMdnsService(rawValue);
            if (cfg.deviceName.length() && !safeVal.length()) {
                request->send(400, mime_text_plain, "Choose a device name containing a letter or number.");
                return;
            }
            const bool valChanged = (!cfg.deviceName.equalsIgnoreCase(safeVal)) || (rawValue != cfg.deviceName);
            if (!standaloneApMode){
                needsRestart = needsRestart || valChanged;
            }
            if (valChanged) {
                cfg.deviceName = safeVal;
            }
        }

        if (request->hasParam("extraMdnsTag", true)) {
            auto rawValue = request->getParam("extraMdnsTag", true)->value();
            rawValue.trim();
            const auto safeVal = Mdns::sanitizeMdnsService(rawValue);
            const bool valChanged = (!cfg.extraMdnsTag.equalsIgnoreCase(safeVal)) || (rawValue != cfg.extraMdnsTag);
            if (!standaloneApMode) {
                needsRestart = needsRestart || valChanged;
            }
            if (valChanged) {
                cfg.extraMdnsTag = safeVal;
            }
        }

        const bool ethernetEnabled = cfg.led.type == LedType::ANALOG_RGBCCT && flag("ethernetEnabled", cfg.wifi.ethernet);
        if (ethernetEnabled != cfg.wifi.ethernet) {
            cfg.wifi.ethernet = ethernetEnabled;
            needsRestart = true;
        }

        if (!saveSettings(request, cfg)) return;

        if (needsRestart) {
            if (!restartAfterSave(request, 2000)) return;
            request->send(200, mime_application_json, "{\"status\":\"reboot\"}");
            Log::debug("Configuration saved. Rebooting in 2s...");
        }
        else {
            managerScheduleApplyConfig();
            request->send(200, mime_application_json, "{\"status\":\"ok\"}");
        }
    });

    // Raw RGBW channel test
    server.on("/api/test_color", HTTP_POST, [](AsyncWebServerRequest *request) {
        const std::lock_guard<std::mutex> lock(Config::stateMutex);
        if (!authorizeSettings(request)) return;
        if (AnalogDemo::active()) {
            request->send(409, mime_text_plain, "Stop the demo first"); return;
        }
        if (AnalogCalibration::active()) {
            request->send(409, mime_text_plain, "Stop the calibration preview first"); return;
        }
        auto readChannel = [request](const char* name) -> uint8_t {
            if (!request->hasParam(name, true)) {
                return 0;
            }
            return constrain(request->getParam(name, true)->value().toInt(), 0, 255);
        };

        const uint8_t r = readChannel("r");
        const uint8_t g = readChannel("g");
        const uint8_t b = readChannel("b");
        const uint8_t w = readChannel("w");
        const uint8_t ww = readChannel("ww");
        const uint8_t cw = readChannel("cw");

        if (Config::cfg.led.type != LedType::SK6812 && Config::cfg.led.type != LedType::ANALOG_RGBCCT && w > 0) {
            request->send(400, mime_application_json, "{\"status\":\"unsupported\"}");
            return;
        }

        if (Config::cfg.led.type != LedType::ANALOG_RGBCCT && (ww > 0 || cw > 0)) {
            request->send(400, mime_application_json, "{\"status\":\"unsupported\"}");
            return;
        }

        managerTestColor(r, g, b, w, ww, cw);
        request->send(200, mime_application_json, "{\"status\":\"ok\"}");
    });

    // Corrected RGBW test using current unsaved tuning values
    server.on("/api/test_corrected_color", HTTP_POST, [](AsyncWebServerRequest *request) {
        const std::lock_guard<std::mutex> lock(Config::stateMutex);
        if (!authorizeSettings(request)) return;
        if (AnalogDemo::active()) {
            request->send(409, mime_text_plain, "Stop the demo first"); return;
        }
        if (AnalogCalibration::active() || (Config::cfg.led.type == LedType::ANALOG_RGBCCT && Config::cfg.led.analogCalibrationEnabled)) {
            request->send(409, mime_text_plain, "Use the guided Analog Calibration page"); return;
        }
        auto readChannel = [request](const char* name) -> uint8_t {
            if (!request->hasParam(name, true)) {
                return 0;
            }
            return constrain(request->getParam(name, true)->value().toInt(), 0, 255);
        };

        auto readGain = [request](const char* name, uint8_t fallback) -> uint8_t {
            if (!request->hasParam(name, true)) {
                return fallback;
            }
            return constrain(request->getParam(name, true)->value().toInt(), 0, 255);
        };

        const uint8_t r = readChannel("r");
        const uint8_t g = readChannel("g");
        const uint8_t b = readChannel("b");
        const uint8_t w = readChannel("w");
        const uint8_t ww = readChannel("ww");
        const uint8_t cw = readChannel("cw");

        if (Config::cfg.led.type != LedType::SK6812 && Config::cfg.led.type != LedType::ANALOG_RGBCCT && w > 0) {
            request->send(400, mime_application_json, "{\"status\":\"unsupported\"}");
            return;
        }

        LedConfig::OutputCorrection output = Config::cfg.led.output;
        output.red = readGain("outputRed", output.red);
        output.green = readGain("outputGreen", output.green);
        output.blue = readGain("outputBlue", output.blue);
        output.white = readGain("outputWhite", output.white);
        output.redToGreen = readGain("outputRedToGreen", output.redToGreen);
        output.redToBlue = readGain("outputRedToBlue", output.redToBlue);
        output.greenToRed = readGain("outputGreenToRed", output.greenToRed);
        output.greenToBlue = readGain("outputGreenToBlue", output.greenToBlue);
        output.blueToRed = readGain("outputBlueToRed", output.blueToRed);
        output.blueToGreen = readGain("outputBlueToGreen", output.blueToGreen);
        output.warmWhite = readGain("outputWarmWhite", output.warmWhite);
        output.coldWhite = readGain("outputColdWhite", output.coldWhite);
        output.cctNeutralThreshold = readGain("cctNeutralThreshold", output.cctNeutralThreshold);
        output.cctNeutralFeather = readGain("cctNeutralFeather", output.cctNeutralFeather);
        if (request->hasParam("cctWarmKelvin", true)) output.cctWarmKelvin = constrain(request->getParam("cctWarmKelvin", true)->value().toInt(), 1000, 10000);
        if (request->hasParam("cctColdKelvin", true)) output.cctColdKelvin = constrain(request->getParam("cctColdKelvin", true)->value().toInt(), 1000, 10000);
        if (request->hasParam("cctTargetKelvin", true)) output.cctTargetKelvin = constrain(request->getParam("cctTargetKelvin", true)->value().toInt(), 1000, 10000);
        if (request->hasParam("rgbToWhiteConversion", true)) {
            output.rgbToWhite = request->getParam("rgbToWhiteConversion", true)->value().toInt() != 0;
        }

        if (Config::cfg.led.type != LedType::ANALOG_RGBCCT && (ww > 0 || cw > 0)) {
            request->send(400, mime_application_json, "{\"status\":\"unsupported\"}");
            return;
        }

        managerTestColor(r, g, b, w, ww, cw, &output);
        request->send(200, mime_application_json, "{\"status\":\"ok\"}");
    });

    // Current config
    server.on("/api/get_current_config", HTTP_GET, [](AsyncWebServerRequest *request) {
        const std::lock_guard<std::mutex> lock(Config::stateMutex);
        if (!authorizeSettings(request)) return;
        AsyncResponseStream *response = request->beginResponseStream(mime_application_json);                
        const AppConfig& cfg = Config::cfg;
        JsonDocument doc;         
        JsonObject led = doc["config"].to<JsonObject>();
        led["apMode"]       = isAPMode();
        led["architecture"] = getDeviceArch();
        led["board"]        = String(PIO_ENV_NAME);
        led["version"]      = APP_VERSION;
        
        led["type"]     = (int)cfg.led.type;
        led["rgbwOrder"] = (int)cfg.led.rgbwOrder;

        JsonArray segArray = led["segments"].to<JsonArray>();
        cfg.led.serializeSegments(segArray);
        led["segmentSupported"]  = Leds::segmentSupported();  

        led["relay-gpio"]  = cfg.led.relay.gpio;
        led["relay-inverted"]  = cfg.led.relay.inverted;

        led["numLeds"]  = cfg.led.numLeds;
        led["addonBrightness"] = cfg.led.addonBrightness;
        led["senderLock"] = cfg.led.senderLock;
        led["standbyFadeMs"] = cfg.led.standbyFadeMs;
        led["phaseSpread"] = cfg.led.phaseSpread;
        led["networkRollback"] = cfg.networkRollback;
        led["passwordSet"] = cfg.adminDigest.length() != 0;
        led["storage"] = Storage::status();
        led["calGain"]  = cfg.led.calibration.gain;
        led["calRed"]   = cfg.led.calibration.red;
        led["calGreen"] = cfg.led.calibration.green;
        led["calBlue"]  = cfg.led.calibration.blue;

        led["outputRed"]    = cfg.led.output.red;
        led["outputGreen"]  = cfg.led.output.green;
        led["outputBlue"]   = cfg.led.output.blue;
        led["outputWhite"]  = cfg.led.output.white;
        led["outputRedToGreen"] = cfg.led.output.redToGreen;
        led["outputRedToBlue"] = cfg.led.output.redToBlue;
        led["outputGreenToRed"] = cfg.led.output.greenToRed;
        led["outputGreenToBlue"] = cfg.led.output.greenToBlue;
        led["outputBlueToRed"] = cfg.led.output.blueToRed;
        led["outputBlueToGreen"] = cfg.led.output.blueToGreen;
        led["outputWarmWhite"] = cfg.led.output.warmWhite;
        led["outputColdWhite"] = cfg.led.output.coldWhite;
        led["cctNeutralThreshold"] = cfg.led.output.cctNeutralThreshold;
        led["cctNeutralFeather"] = cfg.led.output.cctNeutralFeather;
        led["cctWarmKelvin"] = cfg.led.output.cctWarmKelvin;
        led["cctColdKelvin"] = cfg.led.output.cctColdKelvin;
        led["cctTargetKelvin"] = cfg.led.output.cctTargetKelvin;
        led["rgbToWhiteConversion"] = cfg.led.output.rgbToWhite;
        led["analogGamma"] = cfg.led.output.analogGamma;
        led["analogDither"] = cfg.led.output.analogDither;
        led["analogCalibrationEnabled"] = cfg.led.analogCalibrationEnabled;
        led["ddp16"] = true;   // accepts 16-bit DDP color (types 0x0C / 0x1C)


        led["brightness"] = cfg.led.brightness;
        led["r"]          = cfg.led.r;
        led["g"]          = cfg.led.g;
        led["b"]          = cfg.led.b;
        led["standbyOff"] = cfg.led.standbyOff;
        led["effect"]     = cfg.led.effect;

        led["deviceName"]   = cfg.deviceName;
        led["extraMdnsTag"] = cfg.extraMdnsTag;

        led["ssid"] = cfg.wifi.ssid;
        led["ethernetEnabled"] = cfg.wifi.ethernet;

        serializeJson(doc, *response);
        request->send(response);
    });

    // Internal stats API
    server.on("/api/stats", HTTP_GET, [](AsyncWebServerRequest *request) {
        const std::lock_guard<std::mutex> lock(Config::stateMutex);
        if (!authorizeSettings(request)) return;
        AsyncResponseStream *response = request->beginResponseStream(mime_application_json);
        const AppConfig& cfg = Config::cfg;
        JsonDocument doc;
        
        doc["VERSION"] = APP_VERSION;
        doc["DEVICE"] = cfg.deviceName;
        #if defined(ARDUINO_ARCH_ESP32) && defined(WEBSERVER_USE_ETHERNET)
            if (auto eth = ETH.localIP(), wifi = WiFi.localIP(); eth != IPAddress(0,0,0,0) && wifi != IPAddress(0,0,0,0)) {
                doc["IP"] = eth.toString() + " " + wifi.toString();
            } else {
                doc["IP"] = (eth != IPAddress(0,0,0,0)) ? eth.toString() : wifi.toString();
            }
        #else
            doc["IP"]     = WiFi.localIP().toString();
        #endif
        doc["RSSI"]   = String(WiFi.RSSI()) + " dBm";
        doc["UPTIME"] = String(millis() / 1000);
        doc["HEAP"]   = String(getFreeHeap() / 1024) + " kB";
        doc["ARCH"]   = getDeviceArch();
        doc["FPS"]    = stats.lastIntervalRenderedFrames;
        doc["SKIPPED"]    = stats.lastIntervalSkippedFrames;
        doc["STORAGE"] = Storage::status();
        doc["OTA"] = otaStatus();
        doc["OTA_PENDING"] = otaPending();
        doc["RECONNECTS"] = stats.reconnects;
        doc["SENDER"] = Volatile::state.live ? IPAddress(Volatile::state.senderIp).toString() : "Idle";
        #if defined(ARDUINO_ARCH_ESP32)
        doc["RESET"] = int(esp_reset_reason());
        #endif

        serializeJson(doc, *response);
        request->send(response);
    });

    // Not found and captivity mode
    server.onNotFound([](AsyncWebServerRequest *request) {        
        if (isAPMode() && request->method() == HTTP_GET) {
            Log::debug("404 Not Found: ", request->url());
            request->redirect("/");
        }
        else {
            #ifdef DEBUG_LOG
                String method = request->methodToString();
                String contentType = request->contentType();
                if (contentType.length() == 0) {
                    contentType = "unknown";
                }
                Log::debug("404 Not Found: " + request->url() + " | Method: " + method + " | Content-Type: " + contentType);
            #endif
            request->send(404, mime_text_plain, "Not found");
        }
    });

    setupStaticHandlers(server);
}

void sendEmbeddedFile(AsyncWebServerRequest *request, const uint8_t* content, uint32_t len, const char* contentType)
{
    AsyncWebServerResponse *response = request->beginResponse(200, contentType, content, len);

    if (response != nullptr) 
    {
        response->addHeader(F("Content-Encoding"), F("gzip"));
        response->addHeader(F("Connection"), F("close"));
        if (strcmp(contentType, "application/javascript") == 0 || strcmp(contentType, "text/css") == 0 || strcmp(contentType, "image/png") == 0) 
        {
            #ifdef DEBUG_LOG
                response->addHeader(F("Cache-Control"), F("no-store, no-cache, must-revalidate, max-age=0"));
            #else
                response->addHeader(F("Cache-Control"), F("public, max-age=31536000, immutable"));
            #endif
        }
        request->send(response);
    }
}

// resources are generated by web_embedder.py
void setupStaticHandlers(AsyncWebServer& server)
{
    for (uint16_t i = 0; i < webResourcesCount; i++)
    {
        const char* currentUrl;
        #if defined(ESP8266)
            currentUrl = (const char*)pgm_read_ptr(&(webResources[i].url));
        #else
            currentUrl = webResources[i].url;
        #endif

        auto handler = [i](AsyncWebServerRequest *request)
        {
            if (request->url().endsWith(".html")) {
                const std::lock_guard<std::mutex> lock(Config::stateMutex);
                if (!authorizeSettings(request)) return;
            }
            WebResource res;
            #if defined(ESP8266)
                memcpy_P(&res, &webResources[i], sizeof(WebResource));
            #else
                res = webResources[i];
            #endif
            sendEmbeddedFile(request, res.data, res.len, res.mime);
        };

        server.on(currentUrl, HTTP_GET, handler);

        if (strcmp(currentUrl, "/index.html") == 0) 
        {
            server.on("/", HTTP_GET, handler);
        }
    }
}
