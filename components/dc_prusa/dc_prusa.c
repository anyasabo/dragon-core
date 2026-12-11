// SPDX-License-Identifier: MIT
#include "dc_prusa.h"
#include "dc_prusa_freshness.h"
#include "dc_prusa_material.h"
#include "dc_prusa_parse.h"
#include "dc_prusa_poll_log.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "nvs.h"
#include "cJSON.h"

#include <math.h>
#include <string.h>

static const char *TAG = "dc_prusa";

#define NVS_NS        "app_nvs"
#define KEY_HOST      "pr_host"
#define KEY_PORT      "pr_port"
#define KEY_APIKEY    "pr_key"

// The poll period (5 s, socket-starved nhttp) and the backoff while the printer
// does not answer are in dc_prusa_poll_log.h.
#define HTTP_TIMEOUT_MS  4000         // /api/v1/status (the freshness-critical poll)
// ESP-IDF applies this timeout to each network operation/read, not to the whole
// response. A fragmented /job response can therefore run longer than this.
#define MATERIAL_TIMEOUT_MS 2000
#define RESP_MAX         1536         // /api/v1/status is ~300-400 B; generous
#define JOB_RESP_MAX     4096         // /api/v1/job carries file.meta (larger)
// Material token cap + per-tool max live in dc_prusa_parse.h (DC_PRUSA_MAT_MAX /
// DC_PRUSA_TOOLS_MAX) so the parsers and their host test share one definition.

static SemaphoreHandle_t s_lock = NULL;
static TaskHandle_t      s_task = NULL;
static TaskHandle_t      s_material_task = NULL;
static esp_http_client_handle_t s_status_client = NULL;
static esp_http_client_handle_t s_material_client = NULL;
static dc_prusa_config_t s_cfg = {0};
static dc_prusa_status_t s_status = {
    .state = DC_PRUSA_DISABLED,
    .online = false,
    .bed_temp = NAN,
    .bed_target = 0.0f,
    .chamber_temp = NAN,
    .chamber_target = NAN,
    .printer_state = "",
    .material = "",
    .status_age_ms = UINT32_MAX,
};
_Static_assert(sizeof(s_status.printer_state) == DC_PRUSA_STATE_MAX,
               "printer_state and the parsed state must have the same size");
static int64_t s_status_us = 0;  // monotonic timestamp of last complete status sample
static int64_t s_material_us = 0; // monotonic timestamp of last material sample
static dc_prusa_stats_t s_stats = {0};   // under s_lock
static dc_prusa_poll_log_t s_poll_log = {0};   // only the poll task touches it
static bool s_cfg_changed = false;   // under s_lock: set_config() ran, the poll task resets s_poll_log

const char *dc_prusa_fail_kind_str(dc_prusa_fail_kind_t kind)
{
    switch (kind) {
    case DC_PRUSA_FAIL_CONNECT:     return "connect";
    case DC_PRUSA_FAIL_RESPONSE:    return "response";
    case DC_PRUSA_FAIL_HTTP_STATUS: return "http_status";
    case DC_PRUSA_FAIL_AUTH:        return "auth";
    case DC_PRUSA_FAIL_BODY:        return "body";
    default:                        return "?";
    }
}

const char *dc_prusa_state_str(dc_prusa_state_t s)
{
    switch (s) {
    case DC_PRUSA_DISABLED:    return "disabled";
    case DC_PRUSA_CONNECTING:  return "connecting";
    case DC_PRUSA_ONLINE:      return "online";
    case DC_PRUSA_AUTH_FAILED: return "auth_failed";
    case DC_PRUSA_OFFLINE:     return "offline";
    default:                   return "?";
    }
}

// ---------- config persistence ----------

static void apply_defaults(dc_prusa_config_t *c)
{
    if (c->port == 0) c->port = DC_PRUSA_DEFAULT_PORT;
}

static esp_err_t nvs_load(dc_prusa_config_t *out)
{
    memset(out, 0, sizeof(*out));
    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NS, NVS_READONLY, &h);
    if (err != ESP_OK) return err;
    size_t sz = sizeof(out->host);
    err = nvs_get_str(h, KEY_HOST, out->host, &sz);
    if (err != ESP_OK) { nvs_close(h); return err; }   // no host => not configured
    uint16_t p = 0;
    if (nvs_get_u16(h, KEY_PORT, &p) == ESP_OK && p > 0) out->port = p;
    sz = sizeof(out->api_key);
    nvs_get_str(h, KEY_APIKEY, out->api_key, &sz);      // optional
    nvs_close(h);
    apply_defaults(out);
    return ESP_OK;
}

static esp_err_t nvs_save(const dc_prusa_config_t *cfg)
{
    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NS, NVS_READWRITE, &h);
    if (err != ESP_OK) return err;
    err = nvs_set_str(h, KEY_HOST, cfg->host);
    if (err == ESP_OK) err = nvs_set_u16(h, KEY_PORT, cfg->port ? cfg->port : DC_PRUSA_DEFAULT_PORT);
    if (err == ESP_OK) err = nvs_set_str(h, KEY_APIKEY, cfg->api_key);
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err;
}

// ---------- HTTP poll ----------

// Response body buffer — only the single poll task touches it. We read the body with
// the pull-based open/fetch_headers/read loop rather than an ON_DATA event handler
// (whose evt->user_data plumbing yielded a truncated/garbled body here).
static char s_resp[RESP_MAX];

static bool state_is_printing(const char *state);

// Parse one /api/v1/status body into s_status. STRICT + ATOMIC: the pure parser
// (dc_prusa_parse_status) accepts only a body with finite printer.temp_bed AND
// printer.target_bed AND a non-empty printer.state, so a wrong host that answers
// 200 with non-JSON, or a partial body, fails to OFFLINE — it must NEVER leave a
// stale bed_target in place and keep the chamber heating. The optional chamber
// fields are NaN when absent. The sample is committed under the lock in one shot.
static bool parse_status(const char *json)
{
    dc_prusa_status_sample_t sample;
    if (!dc_prusa_parse_status(json, &sample)) return false;

    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool was_printing = state_is_printing(s_status.printer_state);
    bool is_printing = state_is_printing(sample.state);
    if (!is_printing) {
        s_status.material[0] = '\0';
        s_material_us = 0;
    } else if (!was_printing) {
        s_status.material[0] = '\0';
        s_material_us = 0;
    }
    s_status.bed_temp = sample.bed_temp;
    s_status.bed_target = sample.bed_target;
    s_status.chamber_temp = sample.chamber_temp;
    s_status.chamber_target = sample.chamber_target;
    memcpy(s_status.printer_state, sample.state, sizeof(s_status.printer_state));
    s_status_us = esp_timer_get_time();
    s_status.status_age_ms = 0;
    xSemaphoreGive(s_lock);
    return true;
}

// Response buffer for /api/v1/job (separate from s_resp: the job body carries
// file.meta and is larger). Only the material task touches it.
static char s_job[JOB_RESP_MAX];

// True for printer states where a filament is loaded and being laid down, so the
// job's material is meaningful. PrusaLink reports PRINTING/PAUSED during a job.
static bool state_is_printing(const char *state)
{
    return state && (strcmp(state, "PRINTING") == 0 || strcmp(state, "PAUSED") == 0);
}

// The /api/v1/job and /api/printer material parsers are pure and live in
// dc_prusa_parse.h (dc_prusa_parse_job_material / dc_prusa_parse_printer_material)
// so they can be host-tested against real payloads. See tests/.

// Commit (or clear) material only if the response still belongs to the current print.
// Material freshness is tracked separately from the status poll so a stalled
// material request cannot make an old filament appear current indefinitely.
static void commit_material(const char *material, int64_t status_sample_us)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (dc_prusa_material_result_current(status_sample_us, s_status_us,
                                         s_status.state == DC_PRUSA_ONLINE,
                                         state_is_printing(s_status.printer_state))) {
        if (material && material[0]) {
            strncpy(s_status.material, material, sizeof(s_status.material) - 1);
            s_status.material[sizeof(s_status.material) - 1] = '\0';
            s_material_us = esp_timer_get_time();
        } else {
            s_status.material[0] = '\0';
            s_material_us = 0;
        }
    }
    xSemaphoreGive(s_lock);
}

// Set the state under the lock. Returns the old state. Only the caller logs.
static dc_prusa_state_t swap_state(dc_prusa_state_t st)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    dc_prusa_state_t old = s_status.state;
    s_status.state = st;
    s_status.online = (st == DC_PRUSA_ONLINE);
    if (st != DC_PRUSA_ONLINE) {
        // Fail-safe: don't hold a stale bed or chamber follow, or a stale filament zone.
        dc_prusa_status_clear_follow(&s_status);
        s_material_us = 0;
    }
    xSemaphoreGive(s_lock);
    return old;
}

static void set_state(dc_prusa_state_t st)
{
    dc_prusa_state_t old = swap_state(st);
    if (old != st)
        ESP_LOGI(TAG, "%s -> %s", dc_prusa_state_str(old), dc_prusa_state_str(st));
}

// End a failed status poll: count it, set the state, and log it by the rule of
// dc_prusa_poll_log.h. `sock_errno` is the errno of the transport (0 if none).
// The line carries the state change, so set_state() does not log it again.
static void poll_failed(dc_prusa_state_t st, dc_prusa_fail_kind_t kind,
                        int32_t detail, int sock_errno)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (s_stats.failures[kind] < UINT32_MAX) s_stats.failures[kind]++;
    xSemaphoreGive(s_lock);
    dc_prusa_state_t old = swap_state(st);

    // CONNECT and RESPONSE carry an esp_err_t, the others an HTTP status.
    char what[48];
    if (kind == DC_PRUSA_FAIL_CONNECT || kind == DC_PRUSA_FAIL_RESPONSE)
        snprintf(what, sizeof what, "%s", esp_err_to_name(detail));
    else if (kind == DC_PRUSA_FAIL_BODY)
        snprintf(what, sizeof what, "HTTP 200, no valid status JSON");
    else
        snprintf(what, sizeof what, "HTTP %d", (int)detail);

    int64_t now = esp_timer_get_time();
    switch (dc_prusa_poll_log_failure(&s_poll_log, kind, detail, now)) {
    case DC_PRUSA_POLL_LOG_FAILURE:
        ESP_LOGW(TAG, "%s -> %s: %s failed: %s, errno %d (%s)",
                 dc_prusa_state_str(old), dc_prusa_state_str(st),
                 dc_prusa_fail_kind_str(kind), what, sock_errno,
                 sock_errno ? strerror(sock_errno) : "none");
        break;
    case DC_PRUSA_POLL_LOG_SUMMARY:
        ESP_LOGW(TAG, "still %s: %s failed: %s, %u failed polls in %lld s",
                 dc_prusa_state_str(st), dc_prusa_fail_kind_str(kind), what,
                 (unsigned)s_poll_log.streak,
                 (long long)((now - s_poll_log.since_us) / 1000000));
        break;
    default:
        break;
    }
}

// End a successful status poll: set ONLINE and log the end of a failure streak.
static void poll_succeeded(void)
{
    dc_prusa_state_t old = swap_state(DC_PRUSA_ONLINE);
    dc_prusa_poll_log_t ended;
    if (dc_prusa_poll_log_success(&s_poll_log, &ended) == DC_PRUSA_POLL_LOG_RECOVERED) {
        ESP_LOGI(TAG, "%s -> online after %u failed polls in %lld s",
                 dc_prusa_state_str(old), (unsigned)ended.streak,
                 (long long)((esp_timer_get_time() - ended.since_us) / 1000000));
    } else if (old != DC_PRUSA_ONLINE) {
        ESP_LOGI(TAG, "%s -> online", dc_prusa_state_str(old));
    }
}

// GET `path` on the configured host into `buf`. Returns bytes read (>= 0) on HTTP
// 200, or -1 on timeout, open/read failure, or non-200 (e.g. 204 no-job). This runs
// only on the material task; even a fragmented response cannot delay status polling.
static int http_get(esp_http_client_handle_t client, char *url, size_t url_sz,
                    const dc_prusa_config_t *cfg, const char *path,
                    char *buf, size_t buf_sz)
{
    snprintf(url, url_sz, "http://%s:%u%s", cfg->host, (unsigned)cfg->port, path);
    buf[0] = '\0';
    esp_http_client_set_url(client, url);
    esp_http_client_set_method(client, HTTP_METHOD_GET);
    esp_http_client_set_header(client, "X-Api-Key", cfg->api_key);
    esp_http_client_set_header(client, "Accept", "application/json");
    esp_http_client_set_timeout_ms(client, MATERIAL_TIMEOUT_MS);
    if (esp_http_client_open(client, 0) != ESP_OK) return -1;
    if (esp_http_client_fetch_headers(client) < 0) {
        esp_http_client_close(client);
        return -1;
    }
    if (esp_http_client_get_status_code(client) != 200) {
        esp_http_client_close(client);
        return -1;
    }
    int total = 0, r = 0;
    while (total < (int)buf_sz - 1) {
        r = esp_http_client_read(client, buf + total, (int)buf_sz - 1 - total);
        if (r <= 0) break;
        total += r;
    }
    if (r < 0 || total >= (int)buf_sz - 1) {
        esp_http_client_close(client);
        return -1;
    }
    buf[total > 0 ? total : 0] = '\0';
    esp_http_client_close(client);
    return total;
}

// Second poll step: resolve the printing filament, but only while a print is
// active. Prefer the modern v1 /api/v1/job file.meta.filament_type (present for
// PrusaLink-parsed files); when that is absent — e.g. a file sent onto USB, which
// PrusaLink does not parse — fall back to the legacy /api/printer
// telemetry.material (the only reliable signal in that case). Clears the material
// (-> AUTO idle) when neither reports one. Uses the dedicated material client + URL.
static void poll_job(esp_http_client_handle_t client, char *url, size_t url_sz,
                     const dc_prusa_config_t *cfg, int64_t status_sample_us)
{
    char material[DC_PRUSA_MAT_MAX];

    // 1) Modern v1 job metadata.
    int n = http_get(client, url, url_sz, cfg, "/api/v1/job", s_job, JOB_RESP_MAX);
    if (n > 0 && dc_prusa_parse_job_material(s_job, material, sizeof(material))) {
        commit_material(material, status_sample_us);
        return;
    }

    // 2) Legacy telemetry.material fallback (loaded filament, always present).
    n = http_get(client, url, url_sz, cfg, "/api/printer", s_job, JOB_RESP_MAX);
    if (n > 0 && dc_prusa_parse_printer_material(s_job, material, sizeof(material))) {
        commit_material(material, status_sample_us);
        return;
    }

    commit_material(NULL, status_sample_us);   // no material -> AUTO idle
}

static void poll_once(esp_http_client_handle_t client, char *url, size_t url_sz)
{
    dc_prusa_config_t cfg;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    cfg = s_cfg;
    bool cfg_changed = s_cfg_changed;
    s_cfg_changed = false;
    xSemaphoreGive(s_lock);
    // A new host or key starts a new failure streak: its first failure gets a
    // log line, also if it fails as the old one did, and the backoff restarts.
    if (cfg_changed) s_poll_log = (dc_prusa_poll_log_t){0};

    snprintf(url, url_sz, "http://%s:%u/api/v1/status", cfg.host, (unsigned)cfg.port);
    s_resp[0] = '\0';

    // Status polling owns this client and always keeps its full timeout. Material
    // requests use a separate client in a separate task.
    esp_http_client_set_timeout_ms(client, HTTP_TIMEOUT_MS);
    esp_http_client_set_url(client, url);
    esp_http_client_set_method(client, HTTP_METHOD_GET);
    esp_http_client_set_header(client, "X-Api-Key", cfg.api_key);
    esp_http_client_set_header(client, "Accept", "application/json");

    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (s_stats.polls < UINT32_MAX) s_stats.polls++;
    xSemaphoreGive(s_lock);

    esp_err_t err = esp_http_client_open(client, 0);   // 0 = no request body
    if (err != ESP_OK) {
        poll_failed(DC_PRUSA_OFFLINE, DC_PRUSA_FAIL_CONNECT, err,
                    esp_http_client_get_errno(client));
        return;
    }
    int64_t header_len = esp_http_client_fetch_headers(client);
    if (header_len < 0) {
        // ESP_FAIL, or -ESP_ERR_HTTP_EAGAIN after a read timeout.
        esp_err_t why = header_len == ESP_FAIL ? ESP_FAIL : (esp_err_t)-header_len;
        int sock_errno = esp_http_client_get_errno(client);
        esp_http_client_close(client);
        poll_failed(DC_PRUSA_OFFLINE, DC_PRUSA_FAIL_RESPONSE, why, sock_errno);
        return;
    }
    int status = esp_http_client_get_status_code(client);
    if (status == 401) {
        esp_http_client_close(client);
        poll_failed(DC_PRUSA_AUTH_FAILED, DC_PRUSA_FAIL_AUTH, status, 0);
        return;
    }
    if (status != 200) {
        esp_http_client_close(client);
        poll_failed(DC_PRUSA_OFFLINE, DC_PRUSA_FAIL_HTTP_STATUS, status, 0);
        return;
    }
    int total = 0, r;
    while (total < RESP_MAX - 1 &&
           (r = esp_http_client_read(client, s_resp + total, RESP_MAX - 1 - total)) > 0)
        total += r;
    s_resp[total > 0 ? total : 0] = '\0';
    esp_http_client_close(client);
    // Fail safe to OFFLINE unless the body parsed as PrusaLink JSON — a wrong host that
    // answers 200 with non-JSON must never look like a connected printer.
    if (total <= 0 || !parse_status(s_resp)) {
        poll_failed(DC_PRUSA_OFFLINE, DC_PRUSA_FAIL_BODY, 200, 0);
        return;
    }
    poll_succeeded();
    // Keep /job I/O out of this task: ESP-IDF's timeout is per network operation,
    // so a fragmented response can outlast the timeout and stall status polling.
    if (s_material_task) xTaskNotifyGive(s_material_task);
}

static void poll_task(void *arg)
{
    (void)arg;
    static char url[128];
    for (;;) {
        poll_once(s_status_client, url, sizeof(url));
        // dc_prusa_set_config() ends the wait early, so a fixed host or key does
        // not wait for the backoff of a failed one.
        (void)ulTaskNotifyTake(pdTRUE,
                               pdMS_TO_TICKS(dc_prusa_poll_delay_ms(&s_poll_log)));
    }
}

static void material_poll_task(void *arg)
{
    (void)arg;
    static char url[128];
    for (;;) {
        // Notifications coalesce while a previous material response is slow.
        (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);

        dc_prusa_config_t cfg;
        char state[sizeof(s_status.printer_state)];
        int64_t status_sample_us;
        xSemaphoreTake(s_lock, portMAX_DELAY);
        cfg = s_cfg;
        strncpy(state, s_status.printer_state, sizeof(state) - 1);
        state[sizeof(state) - 1] = '\0';
        status_sample_us = s_status_us;
        bool active = s_status.state == DC_PRUSA_ONLINE && state_is_printing(state);
        xSemaphoreGive(s_lock);

        if (!active) {
            commit_material(NULL, status_sample_us);
            continue;
        }
        poll_job(s_material_client, url, sizeof(url), &cfg, status_sample_us);
    }
}

// ---------- public API ----------

esp_err_t dc_prusa_start(void)
{
    if (s_task) return ESP_ERR_INVALID_STATE;
    if (!s_lock) { s_lock = xSemaphoreCreateMutex(); if (!s_lock) return ESP_ERR_NO_MEM; }

    dc_prusa_config_t cfg;
    if (nvs_load(&cfg) != ESP_OK || cfg.host[0] == '\0') {
        ESP_LOGI(TAG, "no PrusaLink host configured; idle");
        set_state(DC_PRUSA_DISABLED);
        return ESP_OK;   // nothing to poll, not an error
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_cfg = cfg;
    xSemaphoreGive(s_lock);
    set_state(DC_PRUSA_CONNECTING);
    ESP_LOGI(TAG, "polling http://%s:%u/api/v1/status every %u ms (up to %u ms while it fails)",
             cfg.host, (unsigned)cfg.port, DC_PRUSA_POLL_PERIOD_MS, DC_PRUSA_POLL_MAX_DELAY_MS);
    // While the printer is off, each failed connect gave three ESP-IDF error lines
    // as well as ours: esp-tls "[sock=N] select() timeout" or "connect() error",
    // transport_base "Failed to open a new connection: N" and HTTP_CLIENT
    // "Connection failed, sock < 0". All three are ESP_LOGE, so ESP_LOG_ERROR
    // keeps them and only ESP_LOG_NONE removes them. poll_failed() logs the same
    // facts (the esp_err_t name and the socket errno) once for each change.
    // Other users of these tags lose their lines too. In DragonBreath, only the
    // read-only Home Assistant MQTT client runs next to dc_prusa, and esp-mqtt
    // logs its own connect errors under the tag mqtt_client.
    esp_log_level_set("esp-tls", ESP_LOG_NONE);
    esp_log_level_set("transport_base", ESP_LOG_NONE);
    esp_log_level_set("HTTP_CLIENT", ESP_LOG_NONE);
    esp_http_client_config_t status_hc = {
        .url = "http://127.0.0.1/api/v1/status",   // replaced per poll
        .timeout_ms = HTTP_TIMEOUT_MS,
        .keep_alive_enable = false,
    };
    esp_http_client_config_t material_hc = {
        .url = "http://127.0.0.1/api/v1/job",      // replaced per request
        .timeout_ms = MATERIAL_TIMEOUT_MS,
        .keep_alive_enable = false,
    };
    // Each task owns its client. Sharing one client would serialize /job reads
    // with the freshness-critical /status poll even though they use separate URLs.
    s_status_client = esp_http_client_init(&status_hc);
    if (!s_status_client) return ESP_ERR_NO_MEM;
    s_material_client = esp_http_client_init(&material_hc);
    if (!s_material_client) {
        esp_http_client_cleanup(s_status_client);
        s_status_client = NULL;
        return ESP_ERR_NO_MEM;
    }
    if (xTaskCreate(material_poll_task, "dc_prusa_mat", 5120, NULL, 3,
                    &s_material_task) != pdPASS) {
        s_material_task = NULL;
        esp_http_client_cleanup(s_material_client);
        esp_http_client_cleanup(s_status_client);
        s_material_client = NULL;
        s_status_client = NULL;
        return ESP_ERR_NO_MEM;
    }
    if (xTaskCreate(poll_task, "dc_prusa", 5120, NULL, 4, &s_task) != pdPASS) {
        s_task = NULL;
        vTaskDelete(s_material_task);
        s_material_task = NULL;
        esp_http_client_cleanup(s_material_client);
        esp_http_client_cleanup(s_status_client);
        s_material_client = NULL;
        s_status_client = NULL;
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

esp_err_t dc_prusa_set_config(const dc_prusa_config_t *cfg)
{
    if (!cfg) return ESP_ERR_INVALID_ARG;
    dc_prusa_config_t c = *cfg;
    apply_defaults(&c);
    esp_err_t err = nvs_save(&c);
    if (err != ESP_OK) return err;
    if (s_lock) {
        xSemaphoreTake(s_lock, portMAX_DELAY);
        s_cfg = c;
        s_cfg_changed = true;
        xSemaphoreGive(s_lock);
    }
    if (s_task) xTaskNotifyGive(s_task);   // poll now, not after the backoff
    return ESP_OK;
}

esp_err_t dc_prusa_get_config(dc_prusa_config_t *out)
{
    if (!out) return ESP_ERR_INVALID_ARG;
    esp_err_t err = nvs_load(out);
    if (err != ESP_OK) {          // unconfigured: return blank + defaults
        memset(out, 0, sizeof(*out));
        apply_defaults(out);
        return ESP_OK;
    }
    return ESP_OK;
}

esp_err_t dc_prusa_get_status(dc_prusa_status_t *out)
{
    if (!out) return ESP_ERR_INVALID_ARG;

    int64_t sample_us = 0;
    if (!s_lock) {
        *out = s_status;
    } else {
        xSemaphoreTake(s_lock, portMAX_DELAY);
        *out = s_status;
        sample_us = s_status_us;
        int64_t material_us = s_material_us;
        xSemaphoreGive(s_lock);
        dc_prusa_material_apply_freshness(out, esp_timer_get_time(), material_us);
    }
    dc_prusa_status_apply_freshness(out, esp_timer_get_time(), sample_us);
    return ESP_OK;
}

esp_err_t dc_prusa_get_stats(dc_prusa_stats_t *out)
{
    if (!out) return ESP_ERR_INVALID_ARG;
    if (!s_lock) {
        *out = (dc_prusa_stats_t){0};
        return ESP_OK;
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    *out = s_stats;
    xSemaphoreGive(s_lock);
    return ESP_OK;
}

esp_err_t dc_prusa_clear_config(void)
{
    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NS, NVS_READWRITE, &h);
    if (err != ESP_OK) return err;
    nvs_erase_key(h, KEY_HOST);
    nvs_erase_key(h, KEY_PORT);
    nvs_erase_key(h, KEY_APIKEY);
    err = nvs_commit(h);
    nvs_close(h);
    return err;
}
