#pragma once
#include <Arduino.h>
struct esp_partition_t { uint32_t address; uint32_t size; const char* label; };
struct esp_app_desc_t { char version[32]; };
enum esp_ota_img_states_t { ESP_OTA_IMG_NEW, ESP_OTA_IMG_PENDING_VERIFY, ESP_OTA_IMG_VALID, ESP_OTA_IMG_INVALID, ESP_OTA_IMG_ABORTED, ESP_OTA_IMG_UNDEFINED };
typedef int esp_err_t;
#ifndef ESP_OK
#define ESP_OK 0
#define ESP_FAIL -1
#endif
extern uint32_t g_slotSize; extern esp_ota_img_states_t g_runState; extern int g_markedValid; extern int g_bootSwitched; extern bool g_otherValid;
inline const esp_partition_t* esp_ota_get_next_update_partition(const esp_partition_t*) { static esp_partition_t p{0x150000, 0, "app1"}; p.size = g_slotSize; return g_slotSize ? &p : nullptr; }
inline const esp_partition_t* esp_ota_get_running_partition() { static esp_partition_t p{0x10000, 0x140000, "app0"}; return &p; }
inline esp_err_t esp_ota_get_state_partition(const esp_partition_t*, esp_ota_img_states_t* s) { *s = g_runState; return ESP_OK; }
inline esp_err_t esp_ota_mark_app_valid_cancel_rollback() { g_markedValid++; g_runState = ESP_OTA_IMG_VALID; return ESP_OK; }
inline esp_err_t esp_ota_get_partition_description(const esp_partition_t*, esp_app_desc_t*) { return g_otherValid ? ESP_OK : ESP_FAIL; }
inline esp_err_t esp_ota_set_boot_partition(const esp_partition_t*) { g_bootSwitched++; return ESP_OK; }
inline void esp_restart() { ESP.restart(); }
