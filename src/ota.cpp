/* ota.cpp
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
#if defined(ESP32)
  #include <Update.h>
#elif defined(ESP8266)
  #include <Updater.h>
#elif defined(ARDUINO_ARCH_RP2040)
  #include <Updater.h>
#endif
#include "ota.h"
#include "manager.h"

#include "web_server.h"
#include "config.h"
#include <atomic>
#if defined(ARDUINO_ARCH_ESP32)
#include <mbedtls/sha256.h>
#endif
#if defined(ARDUINO_ARCH_ESP32) && defined(CONFIG_APP_ROLLBACK_ENABLE)
#include <esp_ota_ops.h>
extern "C" bool verifyRollbackLater() { return true; }
#endif

namespace {
    std::atomic<AsyncWebServerRequest*> owner{nullptr};
    const char* bootStatus = "No pending update. Bootloader rollback support unknown.";
    bool pending = false, settingsFailed = false, checking = false;
    uint32_t checkStarted = 0;
    size_t expected = 0, received = 0;
    #if defined(ARDUINO_ARCH_ESP32)
    mbedtls_sha256_context checksum;
    String digest;
    #endif

    void closeUpload(AsyncWebServerRequest* request) {
        if (owner != request) return;
        #if defined(ARDUINO_ARCH_ESP32)
        if (Update.isRunning()) Update.abort();
        mbedtls_sha256_free(&checksum);
        digest = "";
        #endif
        owner = nullptr;
    }

    bool validImageName(String name) {
        name.toLowerCase();
        String board = PIO_ENV_NAME;
        board.toLowerCase();
        return name.startsWith("ota_hyperk_") && name.endsWith("_" + board + ".bin");
    }

    bool digestMatches() {
        #if defined(ARDUINO_ARCH_ESP32)
        if (digest.length()) {
            unsigned char bytes[32];
            if (mbedtls_sha256_finish(&checksum, bytes) != 0) return false;
            char hex[65];
            for (size_t i = 0; i < 32; ++i) snprintf(hex + 2*i, 3, "%02x", bytes[i]);
            return digest.equalsIgnoreCase(hex);
        }
        #endif
        return true;
    }
}

// Called under stateMutex. A scheduled restart reserves the flash slot even
// after the request and its checksum state have been released.
bool otaBusy() { return owner.load() != nullptr || managerRebootPending(); }
bool otaPending() { return pending; }
const char* otaStatus() { return bootStatus; }

void otaRollback() {
    #if defined(ARDUINO_ARCH_ESP32) && defined(CONFIG_APP_ROLLBACK_ENABLE)
    if (pending && !otaBusy()) {
        // A successful rollback does not return.
        esp_ota_mark_app_invalid_rollback_and_reboot();
        bootStatus = "Rollback failed. Check the previous image and storage.";
    }
    #endif
}

void otaCheckBoot(bool unreadableSettings) {
    #if defined(ARDUINO_ARCH_ESP32) && defined(CONFIG_APP_ROLLBACK_ENABLE)
    esp_ota_img_states_t state;
    if (esp_ota_get_state_partition(esp_ota_get_running_partition(), &state) != ESP_OK) return;
    if (state == ESP_OTA_IMG_NEW) {
        bootStatus = "New image booted without verification. Bootloader rollback unavailable.";
    } else if (state == ESP_OTA_IMG_PENDING_VERIFY) {
        pending = true;
        settingsFailed = unreadableSettings;
        bootStatus = "First boot. Rollback available until startup checks pass.";
        if (settingsFailed) otaRollback();
    } else if (state == ESP_OTA_IMG_VALID) {
        bootStatus = "Running image confirmed.";
    }
    #endif
}

bool otaConfirmRunning() {
    if (otaBusy()) return false;
    #if defined(ARDUINO_ARCH_ESP32) && defined(CONFIG_APP_ROLLBACK_ENABLE)
    if (pending) {
        // IDF confirms the active OTA selection. Never confirm a newly staged
        // image while the old application is still running.
        if (esp_ota_get_boot_partition() != esp_ota_get_running_partition() ||
            esp_ota_mark_app_valid_cancel_rollback() != ESP_OK) {
            bootStatus = "Startup confirmation failed. Restart may roll back the update.";
            return false;
        }
        pending = false;
        bootStatus = "Running image confirmed. Bootloader rollback supported.";
    }
    #endif
    return true;
}

void otaCheckLoop(bool waitingForNetwork) {
    if (!pending || settingsFailed || otaBusy()) return;
    if (waitingForNetwork) {
        checking = false;
        return;
    }
    if (!checking) {
        checking = true;
        checkStarted = millis();
    } else if (uint32_t(millis() - checkStarted) >= 30000U) {
        checking = false;
        otaConfirmRunning();
    }
}

void otaUpdateHandler(AsyncWebServer &server) {
    server.on("/ota", HTTP_POST, [](AsyncWebServerRequest *request) {
        const std::lock_guard<std::mutex> lock(Config::stateMutex);
        if (!authorizeSettings(request)) { closeUpload(request); return; }
        const bool success = request->getAttribute("installed", false);
        closeUpload(request);
        const bool blocked = request->getAttribute("blocked", false);
        auto* response = request->beginResponse(success ? 200 : blocked ? 409 : 400, "text/plain",
            success ? "OK" : blocked ? "Update, reboot or startup checks in progress. Check Stats before retrying." :
            "Upload failed. Check the OTA file, board, size and SHA-256, then retry.");
        response->addHeader("Connection", "close");
        request->send(response);
    }, [](AsyncWebServerRequest *request, String, size_t index, uint8_t *data, size_t len, bool final) {
        if (!index) {
            const std::lock_guard<std::mutex> lock(Config::stateMutex);
            if (request->hasAttribute("started") || !authorizeSettings(request, false)) return;
            request->setAttribute("started", true);
            if (pending || otaBusy()) {
                request->setAttribute("blocked", true);
                return;
            }
            const auto* name = request->getHeader("hyperk-ota-firmware-name");
            const auto* size = request->getHeader("hyperk-ota-firmware-size");
            if (!name || !size || !validImageName(name->value()) || !len) return;
            const String raw = size->value();
            const long bytes = raw.toInt();
            if (bytes <= 0 || String(bytes) != raw) return;
            expected = size_t(bytes);
            received = 0;
            owner = request;
            request->onDisconnect([request]() { closeUpload(request); });
            #if defined(ARDUINO_ARCH_ESP32)
            if (Update.isRunning()) Update.abort();
            mbedtls_sha256_init(&checksum);
            const auto* hash = request->getHeader("hyperk-ota-sha256");
            if (hash) {
                digest = hash->value();
                if (digest.length() != 64 || mbedtls_sha256_starts(&checksum, 0) != 0)
                    return closeUpload(request);
            }
            #elif defined(ESP8266)
            Update.runAsync(true);
            #endif
            if (!Update.begin(expected, U_FLASH)) return closeUpload(request);
        }
        if (owner != request) return;
        if (index != received || len > expected - received) return closeUpload(request);
        #if defined(ARDUINO_ARCH_ESP32)
        if (digest.length() && mbedtls_sha256_update(&checksum, data, len) != 0)
            return closeUpload(request);
        #endif
        if (Update.write(data, len) != len) return closeUpload(request);
        received += len;
        if (final) {
            const std::lock_guard<std::mutex> lock(Config::stateMutex);
            const bool success = received == expected && digestMatches() && Update.end();
            if (success) managerScheduleReboot(1000);
            request->setAttribute("installed", success);
            closeUpload(request);
        }
    });
}
