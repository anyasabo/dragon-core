// SPDX-License-Identifier: MIT
// Private, pure decisions of the dc_wifi boot path (no ESP-IDF calls, host-tested).
#pragma once

#include <stdbool.h>
#include "dc_wifi.h"

// What the boot path does if the STA did not connect inside the boot wait.
typedef enum {
    DC_WIFI_BOOT_FAIL_STA_ONLY = 0,   // OFF: no portal, keep retrying the STA
    DC_WIFI_BOOT_FAIL_START_PORTAL,   // FALLBACK: stop Wi-Fi, start the AP portal
    DC_WIFI_BOOT_FAIL_PROMOTE_AP,     // ALWAYS/TEMP: the concurrent AP becomes the
                                      // portal, and the STA attempt must stop
} dc_wifi_boot_fail_action_t;

dc_wifi_boot_fail_action_t dc_wifi_boot_fail_action(dc_wifi_ap_mode_t mode);

// False while the setup portal runs. The portal routes accept requests without
// auth, so the STA must not join the LAN in this state: a late association or
// IP lease must be dropped.
bool dc_wifi_sta_link_allowed(dc_wifi_state_t state);

// True if a STA_DISCONNECTED reason in this state comes from a join attempt, so
// the setup page must show it. Outside CONNECTING/CONNECTED, a disconnect is our
// own (portal switch, late-join drop, esp_wifi_stop) with reason ASSOC_LEAVE: it
// must not hide the real cause, for example a wrong password.
bool dc_wifi_disc_reason_relevant(dc_wifi_state_t state);

// Fill the STA config of a join from the saved credentials. The caller checked
// them with dc_wifi_ssid_valid() and dc_wifi_password_valid(). A longer string
// is cut at the size of the field.
// STANDARD scans all channels and joins the strongest AP with the SSID
// (WIFI_ALL_CHANNEL_SCAN + WIFI_CONNECT_AP_BY_SIGNAL). The ESP-IDF default fast
// scan stops at the first AP with the SSID and does not compare signals.
// CONSTRAINED keeps the fast scan (see dc_wifi_policy.c). No profile sets an RSSI
// floor, so a network with only weak APs stays reachable.
void dc_wifi_fill_sta_config(wifi_config_t *cfg, const char *ssid, const char *pass,
                             dc_wifi_radio_profile_t radio);
