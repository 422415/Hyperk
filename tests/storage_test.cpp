#include <cassert>
#include <iostream>
#include "LittleFS.h"
#include "storage.h"
#ifdef ARDUINO_ARCH_ESP32
#include "esp_partition.h"
#endif

void checkRecovered() {
    AppConfig restored;
    assert(Storage::loadConfig(restored));
    assert(restored.wifi.ssid == "theater" && restored.wifi.password == "sample");
    assert(restored.led.type == LedType::ANALOG_RGBCCT && restored.led.brightness == 63);
    assert(restored.led.analogCalibrationEnabled && restored.led.analog.red == 0.75f);
    const auto& p = restored.led.analog;
    assert(!restored.led.addonBrightness && p.precision && p.fadeMs == 14);
    assert(restored.led.senderLock && restored.led.phaseSpread && restored.led.standbyFadeMs == 600);
    assert(restored.networkRollback && restored.adminDigest == "test-only");
    assert(p.compensate && p.onset[4] == 78 && p.coolTrim == 0.875f);
    assert(p.matrixEnabled && p.matrix[2] == -0.125f);
    assert(restored.led.numLeds == 0 && restored.led.standbyOff);
}

int main() {
    #ifdef ARDUINO_ARCH_ESP32
    LittleFS.mountOk = false;
    std::memset(partitionData, 0xff, sizeof(partitionData));
    partitionData[sizeof(partitionData)-1] = 0;
    assert(!Storage::begin() && !LittleFS.formats && !Storage::saveConfig(AppConfig{}));
    partitionData[sizeof(partitionData)-1] = 0xff;
    readOk = false;
    assert(!Storage::begin() && !LittleFS.formats);
    readOk = true;
    assert(Storage::begin() && LittleFS.formats == 1);
    #endif
    assert(Storage::begin() && Config::loadConfig());
    AppConfig cfg = Config::cfg;
    cfg.wifi.ssid = "theater";
    cfg.wifi.password = "sample";
    cfg.led.type = LedType::ANALOG_RGBCCT;
    cfg.led.numLeds = 0;
    cfg.led.brightness = 63;
    cfg.led.standbyOff = true;
    cfg.led.analogCalibrationEnabled = true;
    cfg.led.analog.red = 0.75f;
    cfg.led.addonBrightness = false;
    cfg.led.senderLock = cfg.led.phaseSpread = true;
    cfg.led.standbyFadeMs = 600;
    cfg.networkRollback = true;
    cfg.adminDigest = "test-only";
    cfg.led.analog.precision = true;
    cfg.led.analog.fadeMs = 14;
    cfg.led.analog.compensate = true;
    cfg.led.analog.onset[4] = 78;
    cfg.led.analog.coolTrim = 0.875f;
    cfg.led.analog.matrixEnabled = true;
    cfg.led.analog.matrix[2] = -0.125f;
    assert(Config::saveConfig(cfg));
    checkRecovered();

    cfg.led.brightness = 255;
    LittleFS.writeLimit = 50;
    assert(!Config::saveConfig(cfg) && Config::cfg.led.brightness == 63);
    checkRecovered();
    LittleFS.writeLimit = SIZE_MAX;
    for (auto source : {CONFIG_FILE, CONFIG_FILE ".tmp"}) {
        LittleFS.failRename = source;
        assert(!Config::saveConfig(cfg));
        checkRecovered();
    }
    LittleFS.failRename.clear();
    assert(Config::saveConfig(cfg));
    AppConfig current;
    assert(Storage::loadConfig(current) && current.led.brightness == 255);
    LittleFS.files[CONFIG_FILE] = "{";
    checkRecovered();
    assert(std::string(Storage::status()).find("backup") != std::string::npos);
    // Saving after recovery must preserve the only good backup.
    assert(Config::saveConfig(cfg));
    LittleFS.files[CONFIG_FILE] = R"({"wifi":{},"led":{"type":4}})";
    checkRecovered();
    LittleFS.files[CONFIG_FILE] = "{}";
    checkRecovered();
    LittleFS.files[CONFIG_FILE ".bak"] = "invalid";
    LittleFS.files["/other"] = "keep";
    AppConfig defaults;
    assert(!Storage::loadConfig(defaults) && LittleFS.files.at("/other") == "keep");
    assert(Storage::settingsUnreadable() && !Storage::saveConfig(defaults));
    assert(Storage::factoryReset() && LittleFS.files.size() == 1);
    assert(Storage::loadConfig(defaults) && defaults.wifi.ssid.empty());
    assert(!Storage::settingsUnreadable());
    assert(!defaults.led.analogCalibrationEnabled);
    LittleFS.files[CONFIG_FILE] = R"({"wifi":{"ssid":"old"},"led":{"type":3,"numLeds":1,"brightness":91}})";
    assert(!defaults.led.senderLock && !defaults.led.phaseSpread && !defaults.led.standbyFadeMs && !defaults.networkRollback);
    assert(Storage::loadConfig(defaults) && defaults.wifi.ssid == "old" && defaults.led.brightness == 91);
    assert(!defaults.led.analogCalibrationEnabled);
    LittleFS.files[CONFIG_FILE] = R"({"wifi":{"ssid":"old"},"led":{"type":3,"numLeds":1,"brightness":91},"analogCalibration":{"version":2,"red":1,"green":0.9,"blue":1,"whiteLevel":1,"warmFraction":0.3,"whiteMix":0.5}})";
    assert(Storage::loadConfig(defaults) && defaults.led.analogCalibrationEnabled && defaults.led.addonBrightness);
    const auto& p = defaults.led.analog;
    assert(std::abs(p.green - 0.9f) < 1e-6f && p.whiteMix == 0.5f && p.warmTrim == 1 && p.coolTrim == 1);
    assert(!p.precision && !p.fadeMs && !p.compensate && !p.matrixEnabled);
    defaults.led.analogCalibrationEnabled = false;
    assert(Storage::saveConfig(defaults));
    AppConfig legacy;
    assert(Storage::loadConfig(legacy) && !legacy.led.analogCalibrationEnabled);
    assert(legacy.led.analog.whiteMix == 0.5f);
    legacy.led.analogCalibrationEnabled = true;
    legacy.led.analog.fadeMs = 40;
    assert(Storage::saveConfig(legacy));
    JsonDocument stored;
    assert(!deserializeJson(stored, LittleFS.files.at(CONFIG_FILE)));
    assert(stored["analogCalibration"]["fadeMs"] == 20); // readable by alpha1
    assert(Storage::loadConfig(legacy) && legacy.led.analog.fadeMs == 40);
    LittleFS.files[CONFIG_FILE] = R"({"wifi":{},"led":{},"analogCalibration":{"version":2,"red":999}})";
    assert(Storage::loadConfig(legacy) && !legacy.led.analogCalibrationEnabled);
    assert(std::string(Storage::status()).find("rejected") != std::string::npos);
    legacy.led.brightness = 81;
    assert(Storage::saveConfig(legacy));
    assert(!deserializeJson(stored, LittleFS.files.at(CONFIG_FILE)));
    assert(stored["analogCalibration"]["red"] == 999 && stored["led"]["brightness"] == 81);
    legacy.led.analogCalibrationEnabled = true;
    assert(Storage::saveConfig(legacy));
    assert(Storage::loadConfig(legacy) && legacy.led.analogCalibrationEnabled);
    std::cout << "Settings persistence, interrupted saves, recovery and reset passed\n";
}
