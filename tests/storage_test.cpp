#include <cassert>
#include <iostream>
#include "LittleFS.h"
#include "storage.h"

void checkRecovered() {
    AppConfig restored;
    assert(Storage::loadConfig(restored));
    assert(restored.wifi.ssid == "theater" && restored.wifi.password == "sample");
    assert(restored.led.type == LedType::ANALOG_RGBCCT && restored.led.brightness == 63);
    assert(restored.led.analogCalibrationEnabled && restored.led.analog.red == 0.75f);
    const auto& p = restored.led.analog;
    assert(!restored.led.addonBrightness && p.precision && p.fadeMs == 14);
    assert(p.compensate && p.onset[4] == 78 && p.coolTrim == 0.875f);
    assert(p.matrixEnabled && p.matrix[2] == -0.125f);
    assert(restored.led.numLeds == 0 && restored.led.standbyOff);
}

int main() {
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
    // Saving after recovery must preserve the only good backup.
    assert(Config::saveConfig(cfg));
    LittleFS.files[CONFIG_FILE] = "{}";
    checkRecovered();
    LittleFS.files[CONFIG_FILE ".bak"] = "invalid";
    LittleFS.files["/other"] = "keep";
    AppConfig defaults;
    assert(!Storage::loadConfig(defaults) && LittleFS.files.at("/other") == "keep");
    assert(Storage::factoryReset() && LittleFS.files.size() == 1);
    assert(Storage::loadConfig(defaults) && defaults.wifi.ssid.empty());
    assert(!defaults.led.analogCalibrationEnabled);
    LittleFS.files[CONFIG_FILE] = R"({"wifi":{"ssid":"old"},"led":{"type":3,"numLeds":1,"brightness":91}})";
    assert(Storage::loadConfig(defaults) && defaults.wifi.ssid == "old" && defaults.led.brightness == 91);
    assert(!defaults.led.analogCalibrationEnabled);
    LittleFS.files[CONFIG_FILE] = R"({"wifi":{"ssid":"old"},"led":{"type":3,"numLeds":1,"brightness":91},"analogCalibration":{"version":2,"red":1,"green":0.9,"blue":1,"whiteLevel":1,"warmFraction":0.3,"whiteMix":0.5}})";
    assert(Storage::loadConfig(defaults) && defaults.led.analogCalibrationEnabled && defaults.led.addonBrightness);
    const auto& p = defaults.led.analog;
    assert(std::abs(p.green - 0.9f) < 1e-6f && p.whiteMix == 0.5f && p.warmTrim == 1 && p.coolTrim == 1);
    assert(!p.precision && !p.fadeMs && !p.compensate && !p.matrixEnabled);
    std::cout << "Settings persistence, interrupted saves, recovery and reset passed\n";
}
