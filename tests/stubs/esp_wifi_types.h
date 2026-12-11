#pragma once

#include <stdint.h>

typedef struct {
    uint8_t ssid[33];
    int8_t rssi;
} wifi_ap_record_t;

// The fields of wifi_config_t that dc_wifi_fill_sta_config() sets, with the
// names and the enum values of ESP-IDF (esp_wifi_types_generic.h).
typedef enum { WIFI_FAST_SCAN = 0, WIFI_ALL_CHANNEL_SCAN } wifi_scan_method_t;
typedef enum { WIFI_CONNECT_AP_BY_SIGNAL = 0, WIFI_CONNECT_AP_BY_SECURITY } wifi_sort_method_t;

typedef struct {
    int8_t rssi;
    int authmode;
} wifi_scan_threshold_t;

typedef struct {
    uint8_t ssid[32];
    uint8_t password[64];
    wifi_scan_method_t scan_method;
    _Bool bssid_set;
    uint8_t bssid[6];
    uint8_t channel;
    wifi_sort_method_t sort_method;
    wifi_scan_threshold_t threshold;
} wifi_sta_config_t;

typedef union {
    wifi_sta_config_t sta;
} wifi_config_t;
