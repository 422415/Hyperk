#pragma once
enum esp_ota_img_states_t { ESP_OTA_IMG_NEW, ESP_OTA_IMG_PENDING_VERIFY, ESP_OTA_IMG_VALID };
constexpr int ESP_OK = 0;
inline esp_ota_img_states_t bootState = ESP_OTA_IMG_PENDING_VERIFY;
inline int bootSlot = 1, confirmations = 0, rollbacks = 0;
inline int esp_ota_get_running_partition() { return 1; }
inline int esp_ota_get_boot_partition() { return bootSlot; }
inline int esp_ota_get_state_partition(int, esp_ota_img_states_t* state) {
    *state = bootState;
    return ESP_OK;
}
inline int esp_ota_mark_app_valid_cancel_rollback() { ++confirmations; return ESP_OK; }
inline int esp_ota_mark_app_invalid_rollback_and_reboot() { ++rollbacks; return -1; }
