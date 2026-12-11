// SPDX-License-Identifier: MIT
#include "dc_wifi_policy.h"

#include <string.h>

dc_wifi_boot_fail_action_t dc_wifi_boot_fail_action(dc_wifi_ap_mode_t mode)
{
    switch (mode) {
    case DC_WIFI_AP_OFF:      return DC_WIFI_BOOT_FAIL_STA_ONLY;
    case DC_WIFI_AP_FALLBACK: return DC_WIFI_BOOT_FAIL_START_PORTAL;
    case DC_WIFI_AP_ALWAYS:
    case DC_WIFI_AP_TEMP:
    default:                  return DC_WIFI_BOOT_FAIL_PROMOTE_AP;
    }
}

bool dc_wifi_sta_link_allowed(dc_wifi_state_t state)
{
    return state != DC_WIFI_STATE_AP_PORTAL;
}

bool dc_wifi_disc_reason_relevant(dc_wifi_state_t state)
{
    return state == DC_WIFI_STATE_STA_CONNECTING || state == DC_WIFI_STATE_STA_CONNECTED;
}

// strnlen() is POSIX, not C11: the host tests build with -std=c11.
static size_t bounded_len(const char *s, size_t max)
{
    size_t n = 0;
    while (n < max && s[n]) n++;
    return n;
}

void dc_wifi_fill_sta_config(wifi_config_t *cfg, const char *ssid, const char *pass,
                             dc_wifi_radio_profile_t radio)
{
    memset(cfg, 0, sizeof(*cfg));
    // An SSID of 32 bytes and a key of 64 digits fill the fields with no NUL.
    memcpy(cfg->sta.ssid, ssid, bounded_len(ssid, sizeof(cfg->sta.ssid)));
    memcpy(cfg->sta.password, pass, bounded_len(pass, sizeof(cfg->sta.password)));
    if (radio == DC_WIFI_RADIO_CONSTRAINED) {
        // Fast scan (the ESP-IDF default). On DragonWheeze (C3 SuperMini, the
        // only CONSTRAINED product), the all-channel scan picked another mesh
        // node at each retry, and DHCP did not complete (26333e0). The join in
        // that log was at -46 dBm: modem sleep dropped the DHCP frames (09ca6a8),
        // and CONSTRAINED now turns modem sleep off. The fast scan stays here
        // because no test showed the all-channel scan to be safe on that board.
        cfg->sta.scan_method = WIFI_FAST_SCAN;
    } else {
        // Strongest AP first. With the fast scan, DragonBreath joined a far AP
        // (channel 11, -82 dBm, 1 Mb/s) and stayed there: ESP-IDF does not roam
        // by itself. The scan takes longer (all channels), which is small next
        // to the 4 s of a join attempt. STANDARD products (DragonBreath,
        // DragonVent) did not use this scan before: 19abbc8 tells that it was
        // added and removed inside 0.29 to 0.30. A retry after a disconnect can
        // join another AP of the mesh. STANDARD has no no-IP watchdog, so an
        // association with no DHCP lease does not start a new scan.
        cfg->sta.scan_method = WIFI_ALL_CHANNEL_SCAN;
    }
    cfg->sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;
}
