/* storage.cpp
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

#include "storage.h"
#include "analog_profile.h"
#include <LittleFS.h>
#if defined(ARDUINO_ARCH_ESP32)
#include <esp_partition.h>
#endif

namespace {
    constexpr auto backupPath = CONFIG_FILE ".bak";
    constexpr auto pendingPath = CONFIG_FILE ".tmp";
    bool mounted = false;
    bool primaryValid = false;

    #if defined(ARDUINO_ARCH_ESP32)
    // LittleFS uses the partition labelled "spiffs" on these boards. A mount
    // failure is only safe to auto-format on a completely erased partition.
    bool erasedPartition() {
        const auto* partition = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, "spiffs");
        if (!partition) return false;
        uint8_t bytes[256];
        for (size_t offset = 0; offset < partition->size; offset += sizeof(bytes)) {
            if (esp_partition_read(partition, offset, bytes, sizeof(bytes)) != ESP_OK) return false;
            for (uint8_t byte : bytes) if (byte != 0xff) return false;
        }
        return true;
    }
    #endif

    bool readConfigFile(const char* path, JsonDocument& doc, size_t expectedSize = 0) {
        File file = LittleFS.open(path, "r");
        if (!file || (expectedSize && file.size() != expectedSize)) return false;
        return !deserializeJson(doc, file) && doc["wifi"].is<JsonObject>() && doc["led"].is<JsonObject>();
    }
}

namespace Storage {
    bool begin() {
        mounted = LittleFS.begin();
        #if defined(ARDUINO_ARCH_ESP32)
            if (!mounted && erasedPartition()) mounted = LittleFS.format() && LittleFS.begin();
        #else
            if (!mounted) mounted = LittleFS.format() && LittleFS.begin();
        #endif
        return mounted;
    }

    bool loadConfig(AppConfig& cfg) {
        JsonDocument doc;
        primaryValid = readConfigFile(CONFIG_FILE, doc);
        if (!primaryValid) {
            if (!LittleFS.exists(CONFIG_FILE) && !LittleFS.exists(backupPath)) return saveConfig(cfg);
            if (!readConfigFile(backupPath, doc)) return false;
            Log::debug("Using previous saved settings");
        }

        cfg.wifi.ssid     = doc["wifi"]["ssid"] | "";
        cfg.wifi.password = doc["wifi"]["password"] | "";
        cfg.wifi.ethernet = doc["wifi"]["ethernet"] | false;
        cfg.deviceName    = doc["deviceName"] | APP_NAME;
        cfg.extraMdnsTag  = doc["extraMdnsTag"] | "wled";

        cfg.led.type       = static_cast<LedType>(doc["led"]["type"] | static_cast<int>(LedType::WS2812));
        cfg.led.rgbwOrder  = static_cast<LedConfig::RgbwOrder>(doc["led"]["rgbwOrder"] | static_cast<int>(LedConfig::RgbwOrder::GRBW));

        if (JsonArray jsonSegments = doc["segments"].as<JsonArray>(); !jsonSegments.isNull() && jsonSegments.size() > 0) {
            cfg.led.deserializeSegments(jsonSegments);
        }
        else {
            Log::debug("Cannot find segments");
            LedConfig::Segment seg;
            seg.data    = doc["led"]["dataPin"]    | 2;
            seg.clock   = doc["led"]["clockPin"]   | 4;
            seg.startIndex = 0;
            cfg.led.segments.clear();
            cfg.led.segments.push_back(seg);
        }

        JsonObject jsonRelay = doc["relay"].as<JsonObject>();
        cfg.led.relay.gpio = jsonRelay["relay-gpio"] | POWER_RELAY_GPIO;
        cfg.led.relay.inverted = jsonRelay["relay-inverted"] | POWER_RELAY_INVERT_BOOL;

        cfg.led.numLeds    = doc["led"]["numLeds"]    | 16;
        cfg.led.brightness = doc["led"]["brightness"] | 255;
        cfg.led.r          = doc["led"]["r"] | 196;
        cfg.led.g          = doc["led"]["g"] | 32;
        cfg.led.b          = doc["led"]["b"] | 8;
        cfg.led.standbyOff = doc["led"]["standbyOff"] | false;
        cfg.led.addonBrightness = doc["led"]["addonBrightness"] | true;
        cfg.led.effect     = doc["led"]["effect"] | 0;

        cfg.led.output.red        = doc["output"]["red"]        | cfg.led.output.red;
        cfg.led.output.green      = doc["output"]["green"]      | cfg.led.output.green;
        cfg.led.output.blue       = doc["output"]["blue"]       | cfg.led.output.blue;
        cfg.led.output.white      = doc["output"]["white"]      | cfg.led.output.white;
        cfg.led.output.redToGreen = doc["output"]["redToGreen"] | cfg.led.output.redToGreen;
        cfg.led.output.redToBlue  = doc["output"]["redToBlue"]  | cfg.led.output.redToBlue;
        cfg.led.output.greenToRed = doc["output"]["greenToRed"] | cfg.led.output.greenToRed;
        cfg.led.output.greenToBlue = doc["output"]["greenToBlue"] | cfg.led.output.greenToBlue;
        cfg.led.output.blueToRed  = doc["output"]["blueToRed"]  | cfg.led.output.blueToRed;
        cfg.led.output.blueToGreen = doc["output"]["blueToGreen"] | cfg.led.output.blueToGreen;
        cfg.led.output.warmWhite  = doc["output"]["warmWhite"]  | cfg.led.output.warmWhite;
        cfg.led.output.coldWhite  = doc["output"]["coldWhite"]  | cfg.led.output.coldWhite;
        cfg.led.output.cctNeutralThreshold = doc["output"]["cctNeutralThreshold"] | cfg.led.output.cctNeutralThreshold;
        cfg.led.output.cctNeutralFeather = doc["output"]["cctNeutralFeather"] | cfg.led.output.cctNeutralFeather;
        cfg.led.output.cctWarmKelvin = doc["output"]["cctWarmKelvin"] | cfg.led.output.cctWarmKelvin;
        cfg.led.output.cctColdKelvin = doc["output"]["cctColdKelvin"] | cfg.led.output.cctColdKelvin;
        cfg.led.output.cctTargetKelvin = doc["output"]["cctTargetKelvin"] | cfg.led.output.cctTargetKelvin;
        cfg.led.output.rgbToWhite = doc["output"]["rgbToWhite"] | cfg.led.output.rgbToWhite;
        cfg.led.output.analogGamma = doc["output"]["analogGamma"] | cfg.led.output.analogGamma;
        cfg.led.output.analogDither = doc["output"]["analogDither"] | cfg.led.output.analogDither;

        const JsonObject analog = doc["analogCalibration"].as<JsonObject>();
        cfg.led.analogCalibrationEnabled = (analog["version"] | 0) == 2 &&
            AnalogColor::readProfile(analog, cfg.led.analog);
        if (!cfg.led.analogCalibrationEnabled) cfg.led.analog = AnalogColor::Profile{};

        cfg.led.calibration.gain  = doc["calibration"]["gain"]  | 0xFF;
        cfg.led.calibration.red   = doc["calibration"]["red"]   | 0xA0;
        cfg.led.calibration.green = doc["calibration"]["green"] | 0xA0;
        cfg.led.calibration.blue  = doc["calibration"]["blue"]  | 0xA0;

        return true;
    }

    bool saveConfig(const AppConfig& cfg) {
        if (!mounted) return false;
        JsonDocument doc;

        doc["wifi"]["ssid"]     = cfg.wifi.ssid;
        doc["wifi"]["password"] = cfg.wifi.password;
        doc["wifi"]["ethernet"] = cfg.wifi.ethernet;
        doc["deviceName"]       = cfg.deviceName;
        doc["extraMdnsTag"]        = cfg.extraMdnsTag;

        doc["led"]["type"]       = static_cast<uint8_t>(cfg.led.type);
        doc["led"]["rgbwOrder"]  = static_cast<uint8_t>(cfg.led.rgbwOrder);

        JsonArray segArray = doc["segments"].to<JsonArray>();
        cfg.led.serializeSegments(segArray);

        JsonObject jsonRelay = doc["relay"].to<JsonObject>();
        jsonRelay["relay-gpio"]     = cfg.led.relay.gpio;
        jsonRelay["relay-inverted"] = cfg.led.relay.inverted;

        doc["led"]["numLeds"]    = cfg.led.numLeds;
        doc["led"]["brightness"] = cfg.led.brightness;
        doc["led"]["r"]          = cfg.led.r;
        doc["led"]["g"]          = cfg.led.g;
        doc["led"]["b"]          = cfg.led.b;
        doc["led"]["standbyOff"] = cfg.led.standbyOff;
        doc["led"]["addonBrightness"] = cfg.led.addonBrightness;
        doc["led"]["effect"]     = cfg.led.effect;

        doc["output"]["red"]        = cfg.led.output.red;
        doc["output"]["green"]      = cfg.led.output.green;
        doc["output"]["blue"]       = cfg.led.output.blue;
        doc["output"]["white"]      = cfg.led.output.white;
        doc["output"]["redToGreen"] = cfg.led.output.redToGreen;
        doc["output"]["redToBlue"]  = cfg.led.output.redToBlue;
        doc["output"]["greenToRed"] = cfg.led.output.greenToRed;
        doc["output"]["greenToBlue"] = cfg.led.output.greenToBlue;
        doc["output"]["blueToRed"]  = cfg.led.output.blueToRed;
        doc["output"]["blueToGreen"] = cfg.led.output.blueToGreen;
        doc["output"]["warmWhite"]  = cfg.led.output.warmWhite;
        doc["output"]["coldWhite"]  = cfg.led.output.coldWhite;
        doc["output"]["cctNeutralThreshold"] = cfg.led.output.cctNeutralThreshold;
        doc["output"]["cctNeutralFeather"] = cfg.led.output.cctNeutralFeather;
        doc["output"]["cctWarmKelvin"] = cfg.led.output.cctWarmKelvin;
        doc["output"]["cctColdKelvin"] = cfg.led.output.cctColdKelvin;
        doc["output"]["cctTargetKelvin"] = cfg.led.output.cctTargetKelvin;
        doc["output"]["rgbToWhite"] = cfg.led.output.rgbToWhite;
        doc["output"]["analogGamma"] = cfg.led.output.analogGamma;
        doc["output"]["analogDither"] = cfg.led.output.analogDither;

        JsonObject analog = doc["analogCalibration"].to<JsonObject>();
        analog["version"] = cfg.led.analogCalibrationEnabled ? 2 : 0;
        AnalogColor::writeProfile(analog, cfg.led.analog);

        doc["calibration"]["gain"]  = cfg.led.calibration.gain;
        doc["calibration"]["red"]   = cfg.led.calibration.red;
        doc["calibration"]["green"] = cfg.led.calibration.green;
        doc["calibration"]["blue"]  = cfg.led.calibration.blue;

        if (doc.overflowed()) return false;
        const size_t expectedSize = measureJson(doc);
        File file = LittleFS.open(pendingPath, "w");
        if (!file) return false;
        const size_t written = serializeJson(doc, file);
        file.flush();
        file.close();

        if (written != expectedSize || !readConfigFile(pendingPath, doc, expectedSize)) {
            LittleFS.remove(pendingPath);
            return false;
        }

        // If power fails between renames, the previous settings are in .bak.
        // Never rotate a damaged primary over the copy we recovered from.
        if (primaryValid) {
            if (!LittleFS.rename(CONFIG_FILE, backupPath)) return false;
            primaryValid = false;
        }
        if (!LittleFS.rename(pendingPath, CONFIG_FILE)) return false;
        primaryValid = true;
        return true;
    }

    bool factoryReset() {
        if (!mounted) return LittleFS.format();
        for (auto path : {pendingPath, backupPath, CONFIG_FILE}) {
            if (LittleFS.exists(path) && !LittleFS.remove(path)) return false;
        }
        primaryValid = false;
        return true;
    }
};
