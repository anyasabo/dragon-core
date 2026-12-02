// Host test for the PrusaLink JSON parsers (dc_prusa_parse.h):
// dc_prusa_parse_status (/api/v1/status -> printer.*),
// dc_prusa_parse_job_material (/api/v1/job -> file.meta.filament_type) and
// dc_prusa_parse_printer_material (legacy /api/printer -> telemetry.material).
// Exercised against real Buddy/PrusaLink payload shapes: scalar + per-tool job
// metadata, the real XL "no file.meta" case, the "---" no-filament sentinel,
// missing fields, malformed JSON, and output truncation.
#include "dc_prusa_parse.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int fails = 0;

static int same_float(float a, float b)
{
    return (isnan(a) && isnan(b)) || a == b;
}

// Expect status parser: want_ok, and (when ok) the chamber fields. NaN matches NaN.
// A false result must not write to `out`.
static void status(const char *name, const char *json, int want_ok,
                   float want_chamber_temp, float want_chamber_target)
{
    dc_prusa_status_sample_t out = { .bed_temp = -1.0f, .bed_target = -1.0f,
                                     .chamber_temp = -1.0f, .chamber_target = -1.0f,
                                     .state = "SENTINEL" };
    bool ok = dc_prusa_parse_status(json, &out);
    int good = (ok == (bool)want_ok) &&
               (!want_ok ? out.chamber_temp == -1.0f && strcmp(out.state, "SENTINEL") == 0
                         : same_float(out.chamber_temp, want_chamber_temp) &&
                           same_float(out.chamber_target, want_chamber_target));
    if (!good) fails++;
    printf("[%s] status %-22s ok=%d chamber=%g target=%g\n", good ? "PASS" : "FAIL",
           name, ok, (double)out.chamber_temp, (double)out.chamber_target);
}

// Expect job parser: want_ok, and (when ok) want_mat equals the token.
static void job(const char *name, const char *json, int want_ok, const char *want_mat)
{
    char out[DC_PRUSA_MAT_MAX] = "SENTINEL";
    bool ok = dc_prusa_parse_job_material(json, out, sizeof(out));
    int good = (ok == (bool)want_ok) &&
               (!want_ok ? strcmp(out, "SENTINEL") == 0        // false must not write
                         : strcmp(out, want_mat) == 0);
    if (!good) fails++;
    printf("[%s] job %-22s ok=%d out=\"%s\"\n", good ? "PASS" : "FAIL", name, ok, out);
}

static void printer(const char *name, const char *json, int want_ok, const char *want_mat)
{
    char out[DC_PRUSA_MAT_MAX] = "SENTINEL";
    bool ok = dc_prusa_parse_printer_material(json, out, sizeof(out));
    int good = (ok == (bool)want_ok) &&
               (!want_ok ? strcmp(out, "SENTINEL") == 0
                         : strcmp(out, want_mat) == 0);
    if (!good) fails++;
    printf("[%s] printer %-18s ok=%d out=\"%s\"\n", good ? "PASS" : "FAIL", name, ok, out);
}

// Stock Buddy firmware /api/v1/status body (no chamber fields).
#define STOCK_PRINTER "\"state\":\"PRINTING\",\"temp_bed\":59.8,\"target_bed\":60.0," \
                      "\"temp_nozzle\":214.9,\"target_nozzle\":215.0,\"axis_z\":2.4," \
                      "\"flow\":100,\"speed\":100,\"fan_hotend\":3800,\"fan_print\":2900"
#define STATUS_JSON(extra) \
    "{\"storage\":{\"path\":\"/usb/\",\"name\":\"usb\",\"read_only\":false}," \
    "\"printer\":{" STOCK_PRINTER extra "}}"

int main(void)
{
    // ---- /api/v1/status ----
    // The bed fields and the state keep the strict contract of the stock firmware.
    {
        dc_prusa_status_sample_t out;
        bool ok = dc_prusa_parse_status(STATUS_JSON(""), &out);
        int good = ok && out.bed_temp == 59.8f && out.bed_target == 60.0f &&
                   strcmp(out.state, "PRINTING") == 0;
        if (!good) fails++;
        printf("[%s] status stock bed fields      bed=%g target=%g state=%s\n",
               good ? "PASS" : "FAIL", (double)out.bed_temp, (double)out.bed_target,
               ok ? out.state : "-");
    }
    // Stock firmware: no chamber fields. The parse succeeds, both chamber values are NaN.
    status("stock: chamber absent", STATUS_JSON(""), 1, NAN, NAN);
    status("chamber + target",
           STATUS_JSON(",\"temp_chamber\":41.5,\"target_chamber\":55"), 1, 41.5f, 55.0f);
    status("target 0 = no target",
           STATUS_JSON(",\"temp_chamber\":28.0,\"target_chamber\":0"), 1, 28.0f, 0.0f);
    // The printer supports the field but has no reading: temp absent or null.
    status("temp absent",          STATUS_JSON(",\"target_chamber\":50"), 1, NAN, 50.0f);
    status("temp null",
           STATUS_JSON(",\"temp_chamber\":null,\"target_chamber\":0"), 1, NAN, 0.0f);
    status("target absent",        STATUS_JSON(",\"temp_chamber\":33.0"), 1, 33.0f, NAN);
    status("target null",
           STATUS_JSON(",\"temp_chamber\":33.0,\"target_chamber\":null"), 1, 33.0f, NAN);
    // A wrong type or a non-finite number is rejected (NaN). It does not fail the parse.
    status("temp string",
           STATUS_JSON(",\"temp_chamber\":\"40\",\"target_chamber\":\"50\""), 1, NAN, NAN);
    status("temp overflow inf",
           STATUS_JSON(",\"temp_chamber\":1e999,\"target_chamber\":-1e999"), 1, NAN, NAN);
    // Finite as a double, infinite as a float.
    status("temp float overflow",
           STATUS_JSON(",\"temp_chamber\":1e300,\"target_chamber\":-1e300"), 1, NAN, NAN);
    // No clamp: the consumer clamps.
    status("no clamp",
           STATUS_JSON(",\"temp_chamber\":-5,\"target_chamber\":250"), 1, -5.0f, 250.0f);
    // The strict bed contract is unchanged. Chamber fields do not save a bad body.
    status("no target_bed",
           "{\"printer\":{\"state\":\"IDLE\",\"temp_bed\":20,"
           "\"temp_chamber\":30,\"target_chamber\":0}}", 0, NAN, NAN);
    status("empty state",
           "{\"printer\":{\"state\":\"\",\"temp_bed\":20,\"target_bed\":0}}",
           0, NAN, NAN);
    status("no printer",           "{\"storage\":{}}", 0, NAN, NAN);
    status("not json",             "<html>PrusaLink</html>", 0, NAN, NAN);
    status("null",                 NULL, 0, NAN, NAN);
    // A long state is truncated safely.
    {
        dc_prusa_status_sample_t out;
        bool ok = dc_prusa_parse_status(
            "{\"printer\":{\"state\":\"VERY_LONG_STATE_NAME\",\"temp_bed\":20,"
            "\"target_bed\":0}}", &out);
        int good = ok && strlen(out.state) == sizeof(out.state) - 1 &&
                   strncmp(out.state, "VERY_LONG_STATE_NAME", sizeof(out.state) - 1) == 0;
        if (!good) fails++;
        printf("[%s] status state truncation   state=%s\n", good ? "PASS" : "FAIL",
               ok ? out.state : "-");
    }

    // ---- /api/v1/job (modern v1) ----
    // Single-toolhead: scalar file.meta.filament_type.
    job("scalar PLA",
        "{\"file\":{\"name\":\"a.gco\",\"meta\":{\"filament_type\":\"PLA\"}}}",
        1, "PLA");

    // Multi-toolhead (XL): pick the PRINTED slot by usage, not slot 0.
    job("per-tool used slot1",
        "{\"file\":{\"meta\":{"
        "\"filament_type per tool\":[\"PLA\",\"PETG\",\"ABS\",\"PC\"],"
        "\"filament used [mm] per tool\":[0,939.9,0,0]}}}",
        1, "PETG");
    job("per-tool used slot3",
        "{\"file\":{\"meta\":{"
        "\"filament_type per tool\":[\"PLA\",\"PETG\",\"ABS\",\"PP\"],"
        "\"filament used [mm] per tool\":[0,0,0,88.1]}}}",
        1, "PP");
    // Per-tool present but no usage array -> slot 0 (pick falls back to primary).
    job("per-tool no usage",
        "{\"file\":{\"meta\":{\"filament_type per tool\":[\"ASA\",\"PETG\"]}}}",
        1, "ASA");
    // Per-tool array but scalar also present: per-tool (used) wins.
    job("per-tool over scalar",
        "{\"file\":{\"meta\":{\"filament_type\":\"PLA\","
        "\"filament_type per tool\":[\"X\",\"ABS\"],"
        "\"filament used [mm] per tool\":[0,10]}}}",
        1, "ABS");

    // The REAL Prusa XL case: a USB-sent file has NO file.meta at all -> no material
    // (so dc_prusa falls through to the legacy /api/printer endpoint).
    job("no meta (USB)",
        "{\"id\":692,\"state\":\"PRINTING\",\"file\":{\"name\":\"HATCH.GCO\","
        "\"display_name\":\"hatch_PP_XL5IS.gcode\",\"path\":\"/usb\"}}",
        0, NULL);
    job("empty meta",       "{\"file\":{\"meta\":{}}}", 0, NULL);
    job("meta empty type",  "{\"file\":{\"meta\":{\"filament_type\":\"\"}}}", 0, NULL);
    job("no file",          "{\"state\":\"PRINTING\"}", 0, NULL);
    job("malformed",        "{\"file\":{\"meta\":{", 0, NULL);
    job("not json",         "totally not json", 0, NULL);
    job("null",             NULL, 0, NULL);

    // ---- /api/printer (legacy OctoPrint-compatible fallback) ----
    printer("telemetry PP",
            "{\"telemetry\":{\"temp-bed\":80.0,\"material\":\"PP\"},"
            "\"state\":{\"text\":\"Printing\"}}",
            1, "PP");
    printer("telemetry PETG", "{\"telemetry\":{\"material\":\"PETG\"}}", 1, "PETG");
    // "---" = no filament loaded -> reject.
    printer("no filament ---", "{\"telemetry\":{\"material\":\"---\"}}", 0, NULL);
    printer("empty material",  "{\"telemetry\":{\"material\":\"\"}}", 0, NULL);
    printer("no material",     "{\"telemetry\":{\"temp-bed\":60.0}}", 0, NULL);
    printer("no telemetry",    "{\"state\":{\"text\":\"Idle\"}}", 0, NULL);
    printer("malformed",       "{\"telemetry\":", 0, NULL);
    printer("null",            NULL, 0, NULL);

    // Output truncation: a material longer than the buffer is written safely.
    {
        char out[6] = {0};   // room for 5 chars + NUL
        const char *j = "{\"telemetry\":{\"material\":\"PCABSXT\"}}";
        bool ok = dc_prusa_parse_printer_material(j, out, sizeof(out));
        int good = ok && strcmp(out, "PCABS") == 0 && out[5] == '\0';
        if (!good) fails++;
        printf("[%s] printer truncation        out=\"%s\"\n", good ? "PASS" : "FAIL", out);
    }

    printf(fails ? "\n%d FAILED\n" : "\nALL PASS\n", fails);
    return fails ? 1 : 0;
}
