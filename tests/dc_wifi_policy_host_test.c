// Host test for the pure dc_wifi boot decisions.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dc_wifi_policy.h"

// Not assert(): the checks must also run when a build adds -DNDEBUG.
#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #expr); \
        exit(1); \
    } \
} while (0)

int main(void)
{
    // A failed boot join: OFF keeps retrying, FALLBACK restarts Wi-Fi as the
    // portal, ALWAYS/TEMP promote the concurrent AP (and stop the STA attempt).
    CHECK(dc_wifi_boot_fail_action(DC_WIFI_AP_OFF) == DC_WIFI_BOOT_FAIL_STA_ONLY);
    CHECK(dc_wifi_boot_fail_action(DC_WIFI_AP_FALLBACK) == DC_WIFI_BOOT_FAIL_START_PORTAL);
    CHECK(dc_wifi_boot_fail_action(DC_WIFI_AP_ALWAYS) == DC_WIFI_BOOT_FAIL_PROMOTE_AP);
    CHECK(dc_wifi_boot_fail_action(DC_WIFI_AP_TEMP) == DC_WIFI_BOOT_FAIL_PROMOTE_AP);

    // The setup portal never shares the device with a LAN link: a late
    // association or IP lease is dropped only in that state.
    CHECK(!dc_wifi_sta_link_allowed(DC_WIFI_STATE_AP_PORTAL));
    CHECK(dc_wifi_sta_link_allowed(DC_WIFI_STATE_INIT));
    CHECK(dc_wifi_sta_link_allowed(DC_WIFI_STATE_STA_CONNECTING));
    CHECK(dc_wifi_sta_link_allowed(DC_WIFI_STATE_STA_CONNECTED));

    // Only a join attempt sets the reason that the setup page shows. Our own
    // portal-state disconnect (ASSOC_LEAVE) keeps e.g. a wrong-password reason.
    CHECK(dc_wifi_disc_reason_relevant(DC_WIFI_STATE_STA_CONNECTING));
    CHECK(dc_wifi_disc_reason_relevant(DC_WIFI_STATE_STA_CONNECTED));
    CHECK(!dc_wifi_disc_reason_relevant(DC_WIFI_STATE_AP_PORTAL));
    CHECK(!dc_wifi_disc_reason_relevant(DC_WIFI_STATE_INIT));

    // The STA join config. STANDARD scans all channels and joins the strongest AP
    // with the SSID. The default fast scan joins the first AP that it hears,
    // which kept the heater on a far AP at -82 dBm.
    {
        wifi_config_t c;
        memset(&c, 0xA5, sizeof c);   // the function must clear the old content
        dc_wifi_fill_sta_config(&c, "home", "secret-pass", DC_WIFI_RADIO_STANDARD);
        CHECK(memcmp(c.sta.ssid, "home", 5) == 0);
        CHECK(memcmp(c.sta.password, "secret-pass", 12) == 0);
        CHECK(c.sta.scan_method == WIFI_ALL_CHANNEL_SCAN);
        CHECK(c.sta.sort_method == WIFI_CONNECT_AP_BY_SIGNAL);
        // No RSSI floor: a network with only weak APs must stay reachable.
        CHECK(c.sta.threshold.rssi == 0);
        CHECK(!c.sta.bssid_set);
        CHECK(c.sta.channel == 0);
    }
    // CONSTRAINED keeps the fast scan: on the weak SuperMini antenna, the
    // all-channel scan moved between mesh nodes at each retry (dragon-core 26333e0).
    {
        wifi_config_t c;
        dc_wifi_fill_sta_config(&c, "home", "", DC_WIFI_RADIO_CONSTRAINED);
        CHECK(c.sta.scan_method == WIFI_FAST_SCAN);
        CHECK(c.sta.password[0] == 0);
    }
    // A 32-byte SSID and a 64-digit key fill the fields with no terminator.
    {
        const char *ssid = "0123456789abcdef0123456789abcdef";
        const char *key = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
        wifi_config_t c;
        dc_wifi_fill_sta_config(&c, ssid, key, DC_WIFI_RADIO_STANDARD);
        CHECK(memcmp(c.sta.ssid, ssid, 32) == 0);
        CHECK(memcmp(c.sta.password, key, 64) == 0);
        CHECK(c.sta.scan_method == WIFI_ALL_CHANNEL_SCAN);
    }

    puts("dc_wifi policy host test passed");
    return 0;
}
