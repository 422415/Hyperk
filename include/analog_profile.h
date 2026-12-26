#pragma once
#include <ArduinoJson.h>
#include "analog_color.h"

namespace AnalogColor {
    // One representation for both the calibration endpoint and config.json.
    inline void writeProfile(JsonObject out, const Profile& p) {
        out["red"] = p.red;
        out["green"] = p.green;
        out["blue"] = p.blue;
        out["whiteLevel"] = p.whiteLevel;
        out["warmFraction"] = p.warmFraction;
        out["whiteMix"] = p.whiteMix;
        out["warmTrim"] = p.warmTrim;
        out["coolTrim"] = p.coolTrim;
        out["precision"] = p.precision;
        out["fadeMs"] = p.fadeMs;
        out["compensate"] = p.compensate;
        out["matrixEnabled"] = p.matrixEnabled;
        auto onset = out["onset"].to<JsonArray>();
        for (auto value : p.onset) onset.add(value);
        auto matrix = out["matrix"].to<JsonArray>();
        for (auto value : p.matrix) matrix.add(value);
    }

    inline bool readProfile(JsonObjectConst in, Profile& p) {
        p = Profile{};
        if (!in["red"].is<float>() || !in["green"].is<float>() || !in["blue"].is<float>() ||
            !in["whiteLevel"].is<float>() || !in["warmFraction"].is<float>() || !in["whiteMix"].is<float>())
            return false;
        p.red = in["red"];
        p.green = in["green"];
        p.blue = in["blue"];
        p.whiteLevel = in["whiteLevel"];
        p.warmFraction = in["warmFraction"];
        p.whiteMix = in["whiteMix"];
        // Original guided profiles contain only the six values above.
        if (!in["warmTrim"].isNull() || !in["matrix"].isNull()) {
            if (!in["warmTrim"].is<float>() || !in["coolTrim"].is<float>() ||
                !in["precision"].is<bool>() || !in["fadeMs"].is<uint8_t>() ||
                !in["compensate"].is<bool>() || !in["matrixEnabled"].is<bool>() ||
                in["onset"].size() != 5 || in["matrix"].size() != 9) return false;
            p.warmTrim = in["warmTrim"];
            p.coolTrim = in["coolTrim"];
            p.precision = in["precision"];
            p.fadeMs = in["fadeMs"];
            p.compensate = in["compensate"];
            p.matrixEnabled = in["matrixEnabled"];
            for (int i = 0; i < 5; ++i) {
                if (!in["onset"][i].is<uint16_t>()) return false;
                p.onset[i] = in["onset"][i];
            }
            for (int i = 0; i < 9; ++i) {
                if (!in["matrix"][i].is<float>()) return false;
                p.matrix[i] = in["matrix"][i];
            }
        }
        return valid(p);
    }
}
