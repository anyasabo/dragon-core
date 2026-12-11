// Host unit test for dc_prusa status freshness/fail-cold filtering, the
// per-tool filament-slot pick used for /api/v1/job material detection, and the
// log and backoff rules of a failed status poll.
#include "dc_prusa_freshness.h"
#include "dc_prusa_material.h"
#include "dc_prusa_poll_log.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int fails = 0;

static void expect_pick(const char *name, int count, const float *used,
                        bool used_known, int want)
{
    int got = dc_prusa_pick_material_slot(count, used, used_known);
    int ok = got == want;
    if (!ok) fails++;
    printf("[%s] pick %-22s want=%d got=%d\n", ok ? "PASS" : "FAIL",
           name, want, got);
}

// Material has its own age so a stalled material worker expires it while the
// independent status sample remains fresh.
static void expect_material(const char *name, int64_t now_us,
                            int64_t status_sample_us, int64_t material_sample_us,
                            const char *want)
{
    dc_prusa_status_t status = { .state = DC_PRUSA_ONLINE, .online = true,
                                 .bed_temp = 56.0f, .bed_target = 70.0f };
    strcpy(status.printer_state, "PRINTING");
    strcpy(status.material, "PETG");
    dc_prusa_status_apply_freshness(&status, now_us, status_sample_us);
    dc_prusa_material_apply_freshness(&status, now_us, material_sample_us);
    int ok = strcmp(status.material, want) == 0;
    if (!ok) fails++;
    printf("[%s] material %-16s want=\"%s\" got=\"%s\"\n", ok ? "PASS" : "FAIL",
           name, want, status.material);
}

static void expect_fresh(const char *name, int64_t now_us, int64_t sample_us, int want)
{
    int got = dc_prusa_status_sample_fresh(now_us, sample_us);
    int ok = got == want;
    if (!ok) fails++;
    printf("[%s] fresh %-16s want=%d got=%d\n", ok ? "PASS" : "FAIL",
           name, want, got);
}

static void expect_material_result_current(const char *name,
                                          int64_t response_sample_us,
                                          int64_t current_sample_us,
                                          bool online, bool printing, int want)
{
    int got = dc_prusa_material_result_current(response_sample_us,
                                               current_sample_us,
                                               online, printing);
    int ok = got == want;
    if (!ok) fails++;
    printf("[%s] material result %-16s want=%d got=%d\n", ok ? "PASS" : "FAIL",
           name, want, got);
}

static void expect_snapshot(const char *name,
                            dc_prusa_status_t status,
                            int64_t now_us,
                            int64_t sample_us,
                            dc_prusa_state_t want_state,
                            int want_online,
                            int want_values,
                            uint32_t want_age_ms)
{
    dc_prusa_status_apply_freshness(&status, now_us, sample_us);
    int values_ok = want_values
        ? isfinite(status.bed_temp) && status.bed_target == 70.0f &&
          status.chamber_temp == 41.5f && status.chamber_target == 55.0f &&
          strcmp(status.printer_state, "PRINTING") == 0
        : isnan(status.bed_temp) && status.bed_target == 0.0f &&
          isnan(status.chamber_temp) && isnan(status.chamber_target) &&
          status.printer_state[0] == '\0';
    int ok = status.state == want_state &&
             status.online == (bool)want_online &&
             status.status_age_ms == want_age_ms &&
             values_ok;
    if (!ok) fails++;
    printf("[%s] snapshot %-13s state=%d online=%d age=%u values=%s\n",
           ok ? "PASS" : "FAIL", name, status.state, status.online,
           status.status_age_ms, values_ok ? "ok" : "wrong");
}

static dc_prusa_status_t populated(dc_prusa_state_t state, bool online)
{
    dc_prusa_status_t status = {
        .state = state,
        .online = online,
        .bed_temp = 56.0f,
        .bed_target = 70.0f,
        .chamber_temp = 41.5f,
        .chamber_target = 55.0f,
    };
    strcpy(status.printer_state, "PRINTING");
    return status;
}

// The poller leaves ONLINE (offline, auth failure, disabled): no follow values stay.
static void expect_not_online(const char *name, dc_prusa_status_t status)
{
    dc_prusa_status_clear_follow(&status);
    int ok = status.bed_target == 0.0f && status.material[0] == '\0' &&
             isnan(status.chamber_temp) && isnan(status.chamber_target);
    if (!ok) fails++;
    printf("[%s] not online %-12s bed_target=%g chamber=%g target=%g material=\"%s\"\n",
           ok ? "PASS" : "FAIL", name, (double)status.bed_target,
           (double)status.chamber_temp, (double)status.chamber_target, status.material);
}

static void expect_log(const char *name, dc_prusa_poll_log_action_t got,
                       dc_prusa_poll_log_action_t want)
{
    int ok = got == want;
    if (!ok) fails++;
    printf("[%s] poll log %-22s want=%d got=%d\n", ok ? "PASS" : "FAIL",
           name, (int)want, (int)got);
}

static void expect_u32(const char *name, uint32_t got, uint32_t want)
{
    int ok = got == want;
    if (!ok) fails++;
    printf("[%s] %-31s want=%u got=%u\n", ok ? "PASS" : "FAIL", name,
           (unsigned)want, (unsigned)got);
}

#define MIN_US (60LL * 1000000LL)

// The log rule of a failed status poll: one line when the failure starts or
// changes, one summary each 10 min while it continues, one line at recovery.
static void test_poll_log(void)
{
    dc_prusa_poll_log_t st = {0};
    dc_prusa_poll_log_t ended;

    expect_log("success, no failure", dc_prusa_poll_log_success(&st, &ended),
               DC_PRUSA_POLL_LOG_NONE);
    expect_log("first failure",
               dc_prusa_poll_log_failure(&st, DC_PRUSA_FAIL_CONNECT, 0x7002, 1 * MIN_US),
               DC_PRUSA_POLL_LOG_FAILURE);
    expect_log("same failure",
               dc_prusa_poll_log_failure(&st, DC_PRUSA_FAIL_CONNECT, 0x7002, 2 * MIN_US),
               DC_PRUSA_POLL_LOG_NONE);
    expect_log("same failure at 9 min",
               dc_prusa_poll_log_failure(&st, DC_PRUSA_FAIL_CONNECT, 0x7002, 10 * MIN_US),
               DC_PRUSA_POLL_LOG_NONE);
    expect_log("same failure at 10 min",
               dc_prusa_poll_log_failure(&st, DC_PRUSA_FAIL_CONNECT, 0x7002, 11 * MIN_US),
               DC_PRUSA_POLL_LOG_SUMMARY);
    expect_log("after summary",
               dc_prusa_poll_log_failure(&st, DC_PRUSA_FAIL_CONNECT, 0x7002, 12 * MIN_US),
               DC_PRUSA_POLL_LOG_NONE);
    expect_log("second summary",
               dc_prusa_poll_log_failure(&st, DC_PRUSA_FAIL_CONNECT, 0x7002, 21 * MIN_US),
               DC_PRUSA_POLL_LOG_SUMMARY);
    expect_log("new kind",
               dc_prusa_poll_log_failure(&st, DC_PRUSA_FAIL_HTTP_STATUS, 503, 22 * MIN_US),
               DC_PRUSA_POLL_LOG_FAILURE);
    expect_log("new detail",
               dc_prusa_poll_log_failure(&st, DC_PRUSA_FAIL_HTTP_STATUS, 500, 23 * MIN_US),
               DC_PRUSA_POLL_LOG_FAILURE);
    expect_log("old kind again",
               dc_prusa_poll_log_failure(&st, DC_PRUSA_FAIL_CONNECT, 0x7002, 24 * MIN_US),
               DC_PRUSA_POLL_LOG_FAILURE);
    expect_u32("streak counts each failure", st.streak, 9);

    expect_log("recovery", dc_prusa_poll_log_success(&st, &ended),
               DC_PRUSA_POLL_LOG_RECOVERED);
    expect_u32("recovery reports the streak", ended.streak, 9);
    int ok = ended.since_us == 1 * MIN_US;
    if (!ok) fails++;
    printf("[%s] recovery reports the start\n", ok ? "PASS" : "FAIL");
    expect_u32("recovery resets the streak", st.streak, 0);
    expect_log("second success", dc_prusa_poll_log_success(&st, &ended),
               DC_PRUSA_POLL_LOG_NONE);

    // A new outage after a recovery logs its first failure again, also with
    // the same kind as the last outage.
    expect_log("new outage",
               dc_prusa_poll_log_failure(&st, DC_PRUSA_FAIL_CONNECT, 0x7002, 25 * MIN_US),
               DC_PRUSA_POLL_LOG_FAILURE);

    // A failure that started before a backwards clock step does not log a summary.
    expect_log("clock rollback",
               dc_prusa_poll_log_failure(&st, DC_PRUSA_FAIL_CONNECT, 0x7002, 1 * MIN_US),
               DC_PRUSA_POLL_LOG_NONE);
}

static uint32_t delay_after(dc_prusa_fail_kind_t kind, uint32_t streak)
{
    dc_prusa_poll_log_t st = { .streak = streak, .kind = kind };
    return dc_prusa_poll_delay_ms(&st);
}

// The poll delay grows while the printer stays unreachable, and is the normal
// period after one failure, so a short loss does not delay the recovery.
// A printer that answers with an error keeps the normal period.
static void test_poll_delay(void)
{
    expect_u32("delay online", delay_after(DC_PRUSA_FAIL_CONNECT, 0), 5000);
    expect_u32("delay 1 failure", delay_after(DC_PRUSA_FAIL_CONNECT, 1), 5000);
    expect_u32("delay 2 failures", delay_after(DC_PRUSA_FAIL_CONNECT, 2), 10000);
    expect_u32("delay 3 failures", delay_after(DC_PRUSA_FAIL_CONNECT, 3), 20000);
    expect_u32("delay 4 failures", delay_after(DC_PRUSA_FAIL_CONNECT, 4), 30000);
    expect_u32("delay 1000 failures", delay_after(DC_PRUSA_FAIL_CONNECT, 1000), 30000);
    expect_u32("delay max streak", delay_after(DC_PRUSA_FAIL_CONNECT, UINT32_MAX), 30000);
    expect_u32("delay no response", delay_after(DC_PRUSA_FAIL_RESPONSE, 10), 5000);
    expect_u32("delay http status", delay_after(DC_PRUSA_FAIL_HTTP_STATUS, 10), 5000);
    expect_u32("delay auth", delay_after(DC_PRUSA_FAIL_AUTH, 10), 5000);
    expect_u32("delay body", delay_after(DC_PRUSA_FAIL_BODY, 10), 5000);
}

// One hour with the printer off: the poll task waits the delay plus the 4 s
// connect timeout. Before this rule, each poll gave 4 lines (about 1600 in 1 h).
static void test_offline_hour(void)
{
    dc_prusa_poll_log_t st = {0};
    int64_t now = 0;
    uint32_t polls = 0, lines = 0;
    while (now < 60 * MIN_US) {
        now += 4000000LL;   // connect timeout
        polls++;
        if (dc_prusa_poll_log_failure(&st, DC_PRUSA_FAIL_CONNECT, 0x7002, now) !=
            DC_PRUSA_POLL_LOG_NONE)
            lines++;
        now += (int64_t)dc_prusa_poll_delay_ms(&st) * 1000;
    }
    expect_u32("offline hour: lines", lines, 6);
    int ok = polls <= 110;
    if (!ok) fails++;
    printf("[%s] offline hour: polls %u <= 110\n", ok ? "PASS" : "FAIL", (unsigned)polls);
}

int main(void)
{
    test_poll_log();
    test_poll_delay();
    test_offline_hour();
    // Timeout boundary: exactly 15 s remains fresh; the first microsecond after
    // it is stale. A backwards monotonic clock is clamped to age zero.
    expect_fresh("never received", 1000000LL, 0, 0);
    expect_fresh("fresh sample", 1000000LL, 999999LL, 1);
    expect_fresh("14.999999 s", 16000000LL, 1000001LL, 1);
    expect_fresh("exactly 15 s", 16000000LL, 1000000LL, 1);
    expect_fresh("15 s + 1 us", 16000001LL, 1000000LL, 0);
    expect_fresh("clock went back", 999999LL, 1000000LL, 1);

    // Delayed material responses are accepted only for the active status sample
    // that triggered them; a newer poll invalidates a slow/fragmented response.
    expect_material_result_current("same print sample", 1000000LL, 1000000LL,
                                   true, true, 1);
    expect_material_result_current("newer status sample", 1000000LL, 6000000LL,
                                   true, true, 0);
    expect_material_result_current("printer offline", 1000000LL, 1000000LL,
                                   false, true, 0);
    expect_material_result_current("print ended", 1000000LL, 1000000LL,
                                   true, false, 0);

    // Full snapshot contract used by dc_prusa_get_status().
    expect_snapshot("fresh online", populated(DC_PRUSA_ONLINE, true),
                    2000000LL, 1000000LL,
                    DC_PRUSA_ONLINE, 1, 1, 1000);
    expect_snapshot("stale online", populated(DC_PRUSA_ONLINE, true),
                    16001000LL, 1000000LL,
                    DC_PRUSA_OFFLINE, 0, 0, 15001);
    expect_snapshot("stale connect", populated(DC_PRUSA_CONNECTING, false),
                    16001000LL, 1000000LL,
                    DC_PRUSA_OFFLINE, 0, 0, 15001);
    expect_snapshot("auth retained", populated(DC_PRUSA_AUTH_FAILED, false),
                    16001000LL, 1000000LL,
                    DC_PRUSA_AUTH_FAILED, 0, 0, 15001);
    expect_snapshot("never sampled", populated(DC_PRUSA_DISABLED, false),
                    1000000LL, 0,
                    DC_PRUSA_DISABLED, 0, 0, UINT32_MAX);
    expect_snapshot("clock rollback", populated(DC_PRUSA_ONLINE, true),
                    999999LL, 1000000LL,
                    DC_PRUSA_ONLINE, 1, 1, 0);

    // A stale snapshot with no chamber reading on stock firmware stays NaN.
    {
        dc_prusa_status_t stock = populated(DC_PRUSA_ONLINE, true);
        stock.chamber_temp = NAN;
        stock.chamber_target = NAN;
        dc_prusa_status_apply_freshness(&stock, 2000000LL, 1000000LL);
        int ok = isnan(stock.chamber_temp) && isnan(stock.chamber_target) &&
                 stock.bed_target == 70.0f;
        if (!ok) fails++;
        printf("[%s] snapshot stock fresh   chamber=%g target=%g\n", ok ? "PASS" : "FAIL",
               (double)stock.chamber_temp, (double)stock.chamber_target);
    }

    // Offline path (set_state): clear the follow values, as for the bed target.
    {
        dc_prusa_status_t s = populated(DC_PRUSA_ONLINE, true);
        strcpy(s.material, "PETG");
        expect_not_online("printing", s);
        dc_prusa_status_t zero = populated(DC_PRUSA_ONLINE, true);
        zero.chamber_target = 0.0f;
        expect_not_online("target 0", zero);
    }

    // Material expires independently, even while the status remains fresh.
    expect_material("fresh keeps", 2000000LL, 1900000LL, 1000000LL, "PETG");
    expect_material("age boundary", 16000000LL, 15900000LL, 1000000LL, "PETG");
    expect_material("worker stalled", 16001000LL, 15900000LL, 1000000LL, "");
    expect_material("no material sample", 2000000LL, 1900000LL, 0, "");

    // Per-tool filament pick for /api/v1/job "filament_type per tool".
    expect_pick("no slots",         0,  NULL, false, -1);
    expect_pick("single no usage",  1,  NULL, false,  0);
    float u_slot1[] = {0.0f, 939.9f, 0.0f, 0.0f};   // XL: only tool 1 printed
    expect_pick("multi tool1 used", 4,  u_slot1, true, 1);
    float u_slot0[] = {512.0f, 0.0f};                // primary tool printed
    expect_pick("multi tool0 used", 2,  u_slot0, true, 0);
    float u_slot3[] = {0.0f, 0.0f, 0.0f, 88.1f};     // last of four
    expect_pick("multi tool3 used", 4,  u_slot3, true, 3);
    float u_none[]  = {0.0f, 0.0f};                   // usage present but all zero
    expect_pick("usage all zero",   2,  u_none, true, 0);
    float u_multi[] = {10.0f, 200.0f};               // most-used wins
    expect_pick("most used wins",   2,  u_multi, true, 1);
    expect_pick("array no usage",   3,  NULL, false,  0);   // usage unknown -> slot 0

    printf(fails ? "\n%d FAILED\n" : "\nALL PASS\n", fails);
    return fails ? 1 : 0;
}
