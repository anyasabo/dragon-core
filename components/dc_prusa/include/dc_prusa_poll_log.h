#pragma once
// Pure, host-testable rules for a failed PrusaLink status poll: when to write a
// log line, and how long to wait before the next poll.
//
// While the printer is off, each poll fails the same way. One line for each poll
// flooded the syslog: about 1600 lines each hour (4 for each poll, 95 % of the
// log). The rule writes one line when a failure starts or changes (a new kind or
// detail), one summary line each DC_PRUSA_POLL_LOG_SUMMARY_US while it continues,
// and one line at the recovery.
#include "dc_prusa.h"

#include <stdbool.h>
#include <stdint.h>

#define DC_PRUSA_POLL_LOG_SUMMARY_US (10LL * 60LL * 1000000LL)

// The poll period while the printer answers, and the longest delay while it does
// not. The printer takes about 30 s to boot, so it is found within about one
// boot time after it comes up. The delay does not change the freshness rule
// (dc_prusa_freshness.h): the first failure already sets the state to offline.
// Only a failed connect backs off. The other kinds come from a printer that
// answers, for example with all its HTTP sockets in use during a print. A
// longer delay there keeps the heater off the printer follow for longer.
#define DC_PRUSA_POLL_PERIOD_MS     5000u
#define DC_PRUSA_POLL_MAX_DELAY_MS  30000u

typedef enum {
    DC_PRUSA_POLL_LOG_NONE = 0,
    DC_PRUSA_POLL_LOG_FAILURE,    // a failure starts, or its kind or detail changes
    DC_PRUSA_POLL_LOG_SUMMARY,    // the same failure continues (each 10 min)
    DC_PRUSA_POLL_LOG_RECOVERED,  // a success ends a failure streak
} dc_prusa_poll_log_action_t;

typedef struct {
    uint32_t streak;              // failed polls since the last success
    int64_t since_us;             // monotonic time of the first failure of the streak
    int64_t last_line_us;         // monotonic time of the last line about the streak
    dc_prusa_fail_kind_t kind;    // the failure of the last line
    int32_t detail;               // esp_err_t or HTTP status of the last line
} dc_prusa_poll_log_t;

// Record one failed poll. Returns the line to write, if any.
static inline dc_prusa_poll_log_action_t
dc_prusa_poll_log_failure(dc_prusa_poll_log_t *st, dc_prusa_fail_kind_t kind,
                          int32_t detail, int64_t now_us)
{
    bool first = st->streak == 0;
    if (st->streak < UINT32_MAX) st->streak++;
    if (first) st->since_us = now_us;
    if (first || kind != st->kind || detail != st->detail) {
        st->kind = kind;
        st->detail = detail;
        st->last_line_us = now_us;
        return DC_PRUSA_POLL_LOG_FAILURE;
    }
    // A backwards clock step gives a negative age: no summary.
    if (now_us - st->last_line_us >= DC_PRUSA_POLL_LOG_SUMMARY_US) {
        st->last_line_us = now_us;
        return DC_PRUSA_POLL_LOG_SUMMARY;
    }
    return DC_PRUSA_POLL_LOG_NONE;
}

// Record one successful poll. If it ends a streak, *ended gets the streak for the
// recovery line, and the state is reset.
static inline dc_prusa_poll_log_action_t
dc_prusa_poll_log_success(dc_prusa_poll_log_t *st, dc_prusa_poll_log_t *ended)
{
    if (st->streak == 0) return DC_PRUSA_POLL_LOG_NONE;
    *ended = *st;
    *st = (dc_prusa_poll_log_t){0};
    return DC_PRUSA_POLL_LOG_RECOVERED;
}

// The delay before the next poll. If the last poll failed to connect, the delay
// is the normal period after 0 or 1 failures, then doubled for each failure, up
// to the maximum. One lost poll thus does not delay the recovery. After a success
// or another kind of failure, the delay is the normal period.
static inline uint32_t dc_prusa_poll_delay_ms(const dc_prusa_poll_log_t *st)
{
    uint32_t delay = DC_PRUSA_POLL_PERIOD_MS;
    if (st->streak == 0 || st->kind != DC_PRUSA_FAIL_CONNECT) return delay;
    uint32_t streak = st->streak;
    for (uint32_t i = 1; i < streak && delay < DC_PRUSA_POLL_MAX_DELAY_MS; i++)
        delay *= 2;
    return delay < DC_PRUSA_POLL_MAX_DELAY_MS ? delay : DC_PRUSA_POLL_MAX_DELAY_MS;
}
