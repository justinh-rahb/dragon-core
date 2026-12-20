// Host unit test for the Bambu report parser (dc_bambu_parse.h): active-filament
// tri-state resolution and filament->zone matching. Pure logic, no ESP deps.
#include "dc_bambu_parse.h"
#include <stdio.h>
#include <string.h>

static int fails = 0;

static void expect_fila(const char *name, const char *json,
                        dc_fila_result_t want_r, const char *want_s)
{
    char got[16];
    dc_fila_result_t r = dc_bambu_active_filament(json, got, sizeof got);
    int ok = (r == want_r) && (want_r != DC_FILA_PRESENT || strcmp(got, want_s) == 0);
    if (!ok) fails++;
    static const char *R[] = { "ABSENT", "EMPTY", "PRESENT" };
    printf("[%s] %-22s want=%s/%-6s got=%s/%s\n", ok ? "PASS" : "FAIL", name,
           R[want_r], want_r == DC_FILA_PRESENT ? want_s : "-",
           R[r], r == DC_FILA_PRESENT ? got : "-");
}

static void expect_fila_update(const char *name, const char *json,
                               dc_bambu_filament_state_t *state,
                               dc_fila_result_t want_r, const char *want_s)
{
    char got[16];
    dc_fila_result_t r = dc_bambu_active_filament_update(json, got, sizeof got, state);
    int ok = (r == want_r) && (want_r != DC_FILA_PRESENT || strcmp(got, want_s) == 0);
    if (!ok) fails++;
    static const char *R[] = { "ABSENT", "EMPTY", "PRESENT" };
    printf("[%s] %-22s want=%s/%-6s got=%s/%s\n", ok ? "PASS" : "FAIL", name,
           R[want_r], want_r == DC_FILA_PRESENT ? want_s : "-",
           R[r], r == DC_FILA_PRESENT ? got : "-");
}

static void expect_pushall_request(const char *name,
                                   dc_bambu_filament_state_t *state, int want)
{
    int got = dc_bambu_filament_take_refresh_request(state);
    int ok = got == want;
    if (!ok) fails++;
    printf("[%s] pushall request %-18s want=%d got=%d\n",
           ok ? "PASS" : "FAIL", name, want, got);
}

static void expect_zone(const char *filament, int want_idx)
{
    static const char *const names[] = { "PLA", "PETG", "ABS", "ASA", "PC", "TPU" };
    int got = dc_bambu_zone_match(filament, names, 6);
    int ok = got == want_idx;
    if (!ok) fails++;
    printf("[%s] zone %-12s want=%d got=%d\n", ok ? "PASS" : "FAIL", filament, want_idx, got);
}

static void expect_active(const char *state, int want)
{
    int got = dc_bambu_gcode_active(state);
    int ok = got == want;
    if (!ok) fails++;
    printf("[%s] gcode %-9s want=%d got=%d\n", ok ? "PASS" : "FAIL", state, want, got);
}

static void expect_phase(const char *state, dc_bambu_gcode_phase_t want)
{
    dc_bambu_gcode_phase_t got = dc_bambu_gcode_phase(state);
    int ok = got == want;
    if (!ok) fails++;
    printf("[%s] phase %-9s want=%d got=%d\n", ok ? "PASS" : "FAIL", state, want, got);
}

static void expect_print_error(const char *json, int want_found, uint32_t want_code)
{
    uint32_t got_code = UINT32_MAX;
    int got_found = dc_bambu_print_error_code(json, &got_code);
    int ok = got_found == want_found && (!want_found || got_code == want_code);
    if (!ok) fails++;
    printf("[%s] print-error want=%d/%u got=%d/%u\n", ok ? "PASS" : "FAIL",
           want_found, (unsigned)want_code, got_found, (unsigned)got_code);
}

static void expect_next_error(const char *name, uint32_t current, int got_phase,
                              dc_bambu_gcode_phase_t phase, int got_code,
                              uint32_t incoming, uint32_t want)
{
    uint32_t got = dc_bambu_next_print_error_code(
        current, got_phase, phase, got_code, incoming);
    int ok = got == want;
    if (!ok) fails++;
    printf("[%s] next-error %-20s want=%u got=%u\n", ok ? "PASS" : "FAIL",
           name, (unsigned)want, (unsigned)got);
}


static void expect_chamber_fresh(const char *name, int64_t now_us,
                                 int64_t sample_us, int want)
{
    int got = dc_bambu_chamber_sample_fresh(now_us, sample_us);
    int ok = got == want;
    if (!ok) fails++;
    printf("[%s] chamber-fresh %-18s want=%d got=%d\n",
           ok ? "PASS" : "FAIL", name, want, got);
}

int main(void)
{
    // --- active-filament tri-state ---
    // PRESENT: AMS active tray carries a type.
    expect_fila("ams tray0 PETG",
        "{\"print\":{\"ams\":{\"ams\":[{\"id\":\"0\",\"tray\":[{\"id\":\"0\",\"tray_type\":\"PETG\"},{\"id\":\"1\",\"tray_type\":\"PLA\"}]}],\"tray_now\":\"0\"},\"vt_tray\":{\"tray_type\":\"\"}}}",
        DC_FILA_PRESENT, "PETG");
    expect_fila("ams tray1 PLA",
        "{\"print\":{\"ams\":{\"ams\":[{\"id\":\"0\",\"tray\":[{\"id\":\"0\",\"tray_type\":\"PETG\"},{\"id\":\"1\",\"tray_type\":\"PLA\"}]}],\"tray_now\":\"1\"}}}",
        DC_FILA_PRESENT, "PLA");
    // PRESENT: a later ordinary AMS unit resolves by unit/tray IDs rather than
    // payload position.
    expect_fila("ams unit1 tray1 PETG-CF",
        "{\"print\":{\"ams\":{\"ams\":[{\"id\":\"0\",\"tray\":[{\"id\":\"0\",\"tray_type\":\"PLA\"}]},{\"id\":\"1\",\"tray\":[{\"id\":\"0\"},{\"id\":\"1\",\"tray_type\":\"PETG-CF\"}]}],\"tray_now\":\"5\"}}}",
        DC_FILA_PRESENT, "PETG-CF");
    // PRESENT: AMS HT is a single-slot unit whose tray_now is the unit ID.
    expect_fila("ams ht unit128 PETG",
        "{\"print\":{\"ams\":{\"ams\":[{\"id\":\"128\",\"tray\":[{\"id\":\"0\",\"tray_type\":\"PETG\"}]}],\"tray_now\":\"128\"}}}",
        DC_FILA_PRESENT, "PETG");
    // PRESENT: external spool.
    expect_fila("ext spool ABS",
        "{\"print\":{\"ams\":{\"tray_now\":\"254\"},\"vt_tray\":{\"id\":\"254\",\"tray_type\":\"ABS\"}}}",
        DC_FILA_PRESENT, "ABS");
    // EMPTY: explicit no-spool (tray_now 255) MUST clear a prior value.
    expect_fila("none tray_now=255",
        "{\"print\":{\"ams\":{\"tray_now\":\"255\"},\"vt_tray\":{\"tray_type\":\"\"}}}",
        DC_FILA_EMPTY, NULL);
    // EMPTY: active AMS slot with an empty type (unloaded) -> clear.
    expect_fila("ams tray0 empty",
        "{\"print\":{\"ams\":{\"ams\":[{\"id\":\"0\",\"tray\":[{\"id\":\"0\",\"tray_type\":\"\"}]}],\"tray_now\":\"0\"}}}",
        DC_FILA_EMPTY, NULL);
    // ABSENT: an ID-only tray does not explicitly report its material.
    expect_fila("ams tray2 missing type",
        "{\"print\":{\"ams\":{\"ams\":[{\"id\":\"0\",\"tray\":[{\"id\":\"2\"}]}],\"tray_now\":\"2\"}}}",
        DC_FILA_ABSENT, NULL);
    // ABSENT: a delta report that omits filament state -> keep prior (no clobber).
    expect_fila("delta no filament",
        "{\"print\":{\"bed_temper\":60.0,\"chamber_temper\":40.0}}",
        DC_FILA_ABSENT, NULL);
    // ABSENT: partial-AMS delta — slot is named (tray_now) but the tray payload is
    // absent. Must NOT clear a known filament (review round 2).
    expect_fila("partial-ams delta",
        "{\"print\":{\"ams\":{\"tray_now\":\"0\"}}}",
        DC_FILA_ABSENT, NULL);
    // ABSENT: external selected (254) but no vt_tray payload in this delta -> keep.
    expect_fila("ext selected, no vt",
        "{\"print\":{\"ams\":{\"tray_now\":\"254\"}}}",
        DC_FILA_ABSENT, NULL);
    // EMPTY: external spool present but explicitly empty -> clear.
    expect_fila("ext spool empty",
        "{\"print\":{\"vt_tray\":{\"id\":\"254\",\"tray_type\":\"\"}}}",
        DC_FILA_EMPTY, NULL);
    // PRESENT: a complete AMS object can still be used when the outer report is
    // truncated later in the controller's reassembly buffer.
    expect_fila("truncated after ams",
        "{\"print\":{\"ams\":{\"ams\":[{\"id\":\"0\",\"tray\":[{\"id\":\"0\"},{\"id\":\"1\",\"tray_type\":\"PETG\"}]}],\"tray_now\":\"1\"},\"bed_temper\":70,\"later_incomplete\":{",
        DC_FILA_PRESENT, "PETG");
    // The reviewer's PETG -> no-spool transition: an EMPTY report tells parse_report
    // to clear the stored PETG (see dc_bambu.c); ABSENT deltas leave it untouched.

    // Missing or truncated material fields preserve prior material; only an
    // explicit empty type or no-spool selection clears it, including AMS HT.
    expect_fila("ams ht missing type",
        "{\"print\":{\"ams\":{\"ams\":[{\"id\":\"128\",\"tray\":[{\"id\":\"0\"}]}],\"tray_now\":\"128\"}}}",
        DC_FILA_ABSENT, NULL);
    expect_fila("ams ht explicit empty",
        "{\"print\":{\"ams\":{\"ams\":[{\"id\":\"128\",\"tray\":[{\"id\":\"0\",\"tray_type\":\"\"}]}],\"tray_now\":\"128\"}}}",
        DC_FILA_EMPTY, NULL);
    expect_fila("ams ht type-only delta",
        "{\"print\":{\"ams\":{\"ams\":[{\"id\":\"128\",\"tray\":[{\"id\":\"0\",\"tray_type\":\"PETG\"}]}]}}}",
        DC_FILA_ABSENT, NULL);
    expect_fila("ams ht truncated tray",
        "{\"print\":{\"ams\":{\"ams\":[{\"id\":\"128\",\"tray\":[{\"id\":\"0\",\"tray_type\":\"PE",
        DC_FILA_ABSENT, NULL);
    expect_fila("ams explicit empty",
        "{\"print\":{\"ams\":{\"ams\":[{\"id\":\"0\",\"tray\":[{\"id\":\"2\",\"tray_type\":\"\"}]}],\"tray_now\":\"2\"}}}",
        DC_FILA_EMPTY, NULL);
    expect_fila("explicit no spool",
        "{\"print\":{\"ams\":{\"tray_now\":\"255\"}}}",
        DC_FILA_EMPTY, NULL);

    // Modern reports may split the selected address and its material across
    // deltas. Keep the selection and material, and ignore stale tray_now data.
    {
        dc_bambu_filament_state_t state = {0};
        expect_fila_update("switch starts on AMS PETG",
            "{\"print\":{\"ams\":{\"ams\":[{\"id\":0,\"tray\":[{\"id\":0,\"tray_type\":\"PETG\"}]}],\"tray_now\":0}}}",
            &state, DC_FILA_PRESENT, "PETG");
        expect_fila_update("external catalog arrives first",
            "{\"print\":{\"vir_slot\":[{\"id\":255,\"tray_type\":\"TPU\"}]}}",
            &state, DC_FILA_ABSENT, NULL);
        expect_fila_update("temporary no selection",
            "{\"print\":{\"device\":{\"extruder\":{\"info\":[{\"snow\":65535}]}}}}",
            &state, DC_FILA_EMPTY, NULL);
        expect_fila_update("external selection arrives later",
            "{\"print\":{\"device\":{\"extruder\":{\"info\":[{\"snow\":65280}]}}}}",
            &state, DC_FILA_PRESENT, "TPU");
    }
    {
        dc_bambu_filament_state_t state = {0};
        // Bambu can report the virtual-slot catalog before selecting the slot.
        // That first delta is not active filament, but its material must be kept.
        expect_fila_update("virtual slot before selection",
            "{\"print\":{\"vir_slot\":[{\"id\":255,\"tray_type\":\"TPU\"}]}}",
            &state, DC_FILA_ABSENT, NULL);
        expect_fila_update("selection after slot catalog",
            "{\"print\":{\"device\":{\"extruder\":{\"info\":[{\"snow\":65280}]}}}}",
            &state, DC_FILA_PRESENT, "TPU");
        expect_pushall_request("catalog already known", &state, 0);
        expect_fila_update("active external cached delta",
            "{\"print\":{\"bed_temper\":60}}", &state,
            DC_FILA_PRESENT, "TPU");
    }
    {
        dc_bambu_filament_state_t state = {0};
        expect_fila_update("modern snow only",
            "{\"print\":{\"device\":{\"extruder\":{\"info\":[{\"snow\":65280}]}}}}",
            &state, DC_FILA_ABSENT, NULL);
        expect_pushall_request("missing catalog", &state, 1);
        expect_pushall_request("one-shot request", &state, 0);
        expect_fila_update("modern slot delta",
            "{\"print\":{\"vir_slot\":[{\"id\":255,\"tray_type\":\"TPU\"}]}}",
            &state, DC_FILA_PRESENT, "TPU");
        expect_pushall_request("catalog refresh arrived", &state, 0);
        expect_fila_update("stale AMS delta",
            "{\"print\":{\"ams\":{\"tray_now\":0},\"ams\":[{\"id\":0,\"tray\":[{\"id\":0,\"tray_type\":\"PETG\"}]}]}}",
            &state, DC_FILA_PRESENT, "TPU");
        expect_fila_update("modern source change",
            "{\"print\":{\"device\":{\"extruder\":{\"info\":[{\"snow\":0}]}}}}",
            &state, DC_FILA_ABSENT, NULL);
        expect_fila_update("AMS material delta",
            "{\"print\":{\"ams\":{\"ams\":[{\"id\":0,\"tray\":[{\"id\":0,\"tray_type\":\"ASA\"}]}]}}}",
            &state, DC_FILA_PRESENT, "ASA");
        expect_fila_update("modern unload",
            "{\"print\":{\"device\":{\"extruder\":{\"info\":[{\"snow\":65535}]}}}}",
            &state, DC_FILA_EMPTY, NULL);
        expect_fila_update("external reselect after unload",
            "{\"print\":{\"device\":{\"extruder\":{\"info\":[{\"snow\":65280}]}}}}",
            &state, DC_FILA_PRESENT, "TPU");
    }

    // Reproduce a P2S pushall report: its active snow field arrives early, but
    // vir_slot is just beyond the old 16 KB RX cap. A clipped report requests
    // refresh but cannot resolve TPU; after reassembly with the larger cap, the
    // same report must resolve the external material.
    {
        const size_t cap = 32768;
        const size_t old_cap = 16384;
        char *large = malloc(cap);
        const char *prefix = "{\"print\":{\"device\":{\"extruder\":{\"info\":[{\"snow\":65280}]}},\"filler\":\"";
        const char *suffix = "\",\"vir_slot\":[{\"id\":\"255\",\"tray_type\":\"TPU\"}]}}";
        size_t n = strlen(prefix);
        memcpy(large, prefix, n);
        memset(large + n, 'x', 17000);
        n += 17000;
        memcpy(large + n, suffix, strlen(suffix) + 1);
        dc_bambu_filament_state_t state = {0};
        char saved = large[old_cap - 1];
        large[old_cap - 1] = '\0';
        expect_fila_update("old RX cap misses P2S virtual slot", large, &state,
                           DC_FILA_ABSENT, NULL);
        expect_pushall_request("P2S virtual slot was clipped", &state, 1);
        large[old_cap - 1] = saved;
        expect_fila_update("expanded RX cap resolves P2S virtual slot", large,
                           &state, DC_FILA_PRESENT, "TPU");
        free(large);
    }

    // --- filament -> zone matching (case-insensitive prefix) ---
    expect_zone("PETG", 1);
    expect_zone("PETG-CF", 1);
    expect_zone("PLA Basic", 0);
    expect_zone("ASA-CF", 3);
    expect_zone("petg", 1);      // case-insensitive
    expect_zone("PVA", -1);      // unknown -> no zone
    expect_zone("", -1);

    // --- longest-prefix wins when a custom profile shadows a built-in ---
    // Combined built-ins + customs, exactly as dc_bambu_zone_target builds the array.
    {
        static const char *const combo[] = { "PLA","PETG","ABS","ASA","PC","TPU","PETG-CF","PA" };
        int n = 8;
        struct { const char *fil; int want; } cases[] = {
            { "PETG-CF Bambu", 6 },   // custom "PETG-CF" beats built-in "PETG"
            { "PETG",          1 },   // plain PETG still the built-in
            { "PAHT-CF",       7 },   // custom "PA" prefix matches
            { "PA6-GF",        7 },
            { "PC",            4 },
            { "PVA",          -1 },
        };
        for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; i++) {
            int got = dc_bambu_zone_match(cases[i].fil, combo, n);
            int ok = got == cases[i].want;
            if (!ok) fails++;
            printf("[%s] custom-zone %-14s want=%d got=%d\n", ok ? "PASS" : "FAIL",
                   cases[i].fil, cases[i].want, got);
        }
    }


    // --- chamber-temperature freshness ---
    // Never-received samples are unavailable; the timeout boundary itself is
    // still fresh, and the first microsecond beyond it is stale. A backwards
    // monotonic-clock delta is clamped to age zero by the helper.
    expect_chamber_fresh("never received", 1000000LL, 0, 0);
    expect_chamber_fresh("fresh sample", 1000000LL, 999999LL, 1);
    expect_chamber_fresh("14.999999 s", 16000000LL, 1000001LL, 1);
    expect_chamber_fresh("exactly 15 s", 16000000LL, 1000000LL, 1);
    expect_chamber_fresh("15 s + 1 us", 16000001LL, 1000000LL, 0);
    expect_chamber_fresh("clock went back", 999999LL, 1000000LL, 1);

    // --- print-state classifier (preheat starts on PREPARE) ---
    expect_active("PREPARE", 1);
    expect_active("RUNNING", 1);
    expect_active("PAUSE",   1);
    expect_active("IDLE",    0);
    expect_active("FINISH",  0);
    expect_active("FAILED",  0);
    expect_active("",        0);

    // --- normalized gcode phases, including the H2D download indication ---
    expect_phase("SLICING",     DC_BAMBU_GCODE_DOWNLOADING);
    expect_phase("DOWNLOAD",    DC_BAMBU_GCODE_DOWNLOADING);
    expect_phase("PREPARE",     DC_BAMBU_GCODE_PREPARING);
    expect_phase("RUNNING",     DC_BAMBU_GCODE_PRINTING);
    expect_phase("PAUSE",       DC_BAMBU_GCODE_PAUSED);
    expect_phase("FINISH",      DC_BAMBU_GCODE_COMPLETE);
    expect_phase("FAILED",      DC_BAMBU_GCODE_ERROR);
    expect_phase("IDLE",        DC_BAMBU_GCODE_IDLE);
    expect_phase("UNRECOGNIZED", DC_BAMBU_GCODE_UNKNOWN);

    // FAILED is also emitted after a deliberate user stop. The accompanying
    // print_error distinguishes that zero-code transition from a real fault.
    expect_print_error("{\"print\":{\"print_error\":0}}", 1, 0);
    expect_print_error("{\"print\":{\"print_error\":1234}}", 1, 1234);
    expect_print_error("{\"print\":{\"print_error\":\"0x04D2\"}}", 1, 1234);
    expect_print_error("{\"print\":{}}", 0, 0);
    expect_print_error("{\"history\":{\"print_error\":77},\"print\":{\"print_error\":12}}", 1, 12);
    expect_print_error("{\"print\":{\"history\":{\"print_error\":77}}}", 0, 0);
    expect_print_error("{\"print\":{\"print_error\":4294967296}}", 0, 0);
    expect_print_error("{\"print\":{\"print_error\":\"1234junk\"}}", 0, 0);

    // A new active/idle phase clears an omitted stale error. FAILED without a
    // new code retains a genuine fault; an explicit zero clears it.
    expect_next_error("RUNNING clears stale", 1234, 1,
                      DC_BAMBU_GCODE_PRINTING, 0, 0, 0);
    expect_next_error("IDLE clears stale", 1234, 1,
                      DC_BAMBU_GCODE_IDLE, 0, 0, 0);
    expect_next_error("FAILED retains", 1234, 1,
                      DC_BAMBU_GCODE_ERROR, 0, 0, 1234);
    expect_next_error("explicit zero", 1234, 1,
                      DC_BAMBU_GCODE_ERROR, 1, 0, 0);

    printf(fails ? "\n%d FAILED\n" : "\nALL PASS\n", fails);
    return fails ? 1 : 0;
}
