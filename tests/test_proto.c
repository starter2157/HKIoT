/**
 * Host-side tests for proto.c.
 *
 * proto.c has no HAL or FreeRTOS dependency, so the frame format can be checked
 * on a laptop in milliseconds instead of on hardware. Run with `make -C tests`.
 */
#include "proto.h"

#include <stdio.h>
#include <string.h>

static int checks = 0;
static int failures = 0;

static void expect_str(const char *what, const char *got, const char *want)
{
    checks++;
    if (strcmp(got, want) != 0) {
        failures++;
        printf("  FAIL %s\n       got  \"%s\"\n       want \"%s\"\n", what, got, want);
    }
}

static void expect_int(const char *what, long got, long want)
{
    checks++;
    if (got != want) {
        failures++;
        printf("  FAIL %s: got %ld, want %ld\n", what, got, want);
    }
}

static void expect_true(const char *what, int cond)
{
    checks++;
    if (!cond) {
        failures++;
        printf("  FAIL %s\n", what);
    }
}

/* ---- checksum ---------------------------------------------------------- */

static void test_checksum_matches_spec_examples(void)
{
    const char *payload = "D,t=24.5,h=61,pitch=1.2,roll=-0.6,vib=0.03,alarm=0,relay=1";

    printf("checksum\n");
    expect_int("spec example D", proto_checksum(payload, strlen(payload)), 0x71);
    expect_int("spec example C", proto_checksum("C,relay=1,mode=manual", 21), 0x08);
    expect_int("empty payload", proto_checksum("", 0), 0x00);
}

/* ---- formatting -------------------------------------------------------- */

static void test_format_data_matches_spec_example(void)
{
    proto_data_t d = {
        .temp_c10 = 245, .humidity = 61, .pitch_d10 = 12,
        .roll_d10 = -6,  .vib_cg = 3,    .alarm = 0, .relay = 1,
    };
    char out[PROTO_MAX_FRAME + 2];
    int  n;

    printf("format_data\n");
    n = proto_format_data(out, sizeof(out), &d);

    expect_true("returns a length", n > 0);
    expect_str("renders the documented frame", out,
               "#D,t=24.5,h=61,pitch=1.2,roll=-0.6,vib=0.03,alarm=0,relay=1*71\n");
    expect_int("length matches strlen", n, (long)strlen(out));
}

static void test_format_data_keeps_sign_on_small_negatives(void)
{
    /* -0.6 must not render as "0.-6" — the sign belongs to the whole frame. */
    proto_data_t d = { .temp_c10 = -5, .humidity = 0, .pitch_d10 = -6,
                       .roll_d10 = -99, .vib_cg = 0, .alarm = 1, .relay = 0 };
    char out[PROTO_MAX_FRAME + 2];

    printf("format_data negatives\n");
    proto_format_data(out, sizeof(out), &d);

    expect_true("temperature -0.5", strstr(out, "t=-0.5") != NULL);
    expect_true("pitch -0.6", strstr(out, "pitch=-0.6") != NULL);
    expect_true("roll -9.9", strstr(out, "roll=-9.9") != NULL);
}

static void test_format_pads_vibration_to_two_decimals(void)
{
    proto_data_t d = { .vib_cg = 5 };
    char out[PROTO_MAX_FRAME + 2];

    printf("format_data vibration\n");
    proto_format_data(out, sizeof(out), &d);
    expect_true("0.05 not 0.5", strstr(out, "vib=0.05") != NULL);
}

static void test_format_rejects_a_buffer_that_is_too_small(void)
{
    proto_data_t d = { .temp_c10 = 245 };
    char small[8];

    printf("format_data bounds\n");
    expect_int("returns -1", proto_format_data(small, sizeof(small), &d), -1);
}

static void test_format_status(void)
{
    char out[PROTO_MAX_FRAME + 2];

    printf("format_status\n");
    proto_format_status(out, sizeof(out), "0.1.0", 1423);
    expect_str("renders the documented frame", out, "#S,fw=0.1.0,up=1423*72\n");
}

/* ---- parsing ----------------------------------------------------------- */

static void test_parse_accepts_spec_examples(void)
{
    proto_cmd_t c;

    printf("parse_cmd\n");
    expect_int("relay+mode accepted",
               proto_parse_cmd("#C,relay=1,mode=manual*08\n", &c), PROTO_OK);
    expect_true("relay present", c.has_relay && c.relay == 1);
    expect_true("mode manual", c.has_mode && c.mode == PROTO_MODE_MANUAL);
    expect_true("setpoint absent", !c.has_sp);

    expect_int("mode+setpoint accepted",
               proto_parse_cmd("#C,mode=auto,sp=28.0*58", &c), PROTO_OK);
    expect_true("mode auto", c.has_mode && c.mode == PROTO_MODE_AUTO);
    expect_int("setpoint in tenths", c.sp_c10, 280);
}

static void test_parse_rejects_bad_frames(void)
{
    proto_cmd_t c;

    printf("parse_cmd rejection\n");
    expect_int("wrong checksum", proto_parse_cmd("#C,relay=1,mode=manual*09", &c),
               PROTO_ERR_CHECKSUM);
    expect_int("no leading hash", proto_parse_cmd("C,relay=1*08", &c),
               PROTO_ERR_FRAMING);
    expect_int("no star", proto_parse_cmd("#C,relay=1", &c), PROTO_ERR_FRAMING);
    expect_int("truncated checksum", proto_parse_cmd("#C,relay=1*0", &c),
               PROTO_ERR_FRAMING);
    expect_int("non-hex checksum", proto_parse_cmd("#C,relay=1*ZZ", &c),
               PROTO_ERR_FRAMING);
    expect_int("null frame", proto_parse_cmd(NULL, &c), PROTO_ERR_FRAMING);
}

static void test_parse_rejects_a_data_frame(void)
{
    proto_cmd_t c;
    char        frame[PROTO_MAX_FRAME + 2];
    proto_data_t d = { .temp_c10 = 245 };

    printf("parse_cmd type\n");
    proto_format_data(frame, sizeof(frame), &d);
    expect_int("a D frame is not a command", proto_parse_cmd(frame, &c),
               PROTO_ERR_TYPE);
}

static void test_parse_ignores_unknown_keys(void)
{
    /* Forward compatibility: one side must be able to add a field. */
    const char *body = "C,relay=1,future=42,mode=auto";
    char        frame[PROTO_MAX_FRAME + 2];
    proto_cmd_t c;

    printf("parse_cmd forward compatibility\n");
    snprintf(frame, sizeof(frame), "#%s*%02X", body,
             proto_checksum(body, strlen(body)));

    expect_int("still accepted", proto_parse_cmd(frame, &c), PROTO_OK);
    expect_true("known keys survived", c.has_relay && c.has_mode);
}

static void test_parse_ignores_out_of_range_values(void)
{
    const char *body = "C,relay=7";
    char        frame[PROTO_MAX_FRAME + 2];
    proto_cmd_t c;

    printf("parse_cmd range\n");
    snprintf(frame, sizeof(frame), "#%s*%02X", body,
             proto_checksum(body, strlen(body)));

    expect_int("frame itself is valid", proto_parse_cmd(frame, &c), PROTO_OK);
    expect_true("but relay=7 is dropped", !c.has_relay);
}

static void test_round_trip(void)
{
    /* Anything the formatter emits must survive its own checksum check. */
    proto_data_t d = { .temp_c10 = -123, .humidity = 100, .pitch_d10 = 1800,
                       .roll_d10 = -1800, .vib_cg = 999, .alarm = 1, .relay = 1 };
    char        frame[PROTO_MAX_FRAME + 2];
    char       *star;
    int         n;

    printf("round trip\n");
    n = proto_format_data(frame, sizeof(frame), &d);
    expect_true("formatted", n > 0);

    star = strchr(frame, '*');
    expect_true("has a star", star != NULL);
    if (star != NULL) {
        char   expect[3];
        size_t payload_len = (size_t)(star - frame - 1);

        snprintf(expect, sizeof(expect), "%02X",
                 proto_checksum(frame + 1, payload_len));
        expect_true("checksum digits agree", strncmp(star + 1, expect, 2) == 0);
    }
}

int main(void)
{
    test_checksum_matches_spec_examples();
    test_format_data_matches_spec_example();
    test_format_data_keeps_sign_on_small_negatives();
    test_format_pads_vibration_to_two_decimals();
    test_format_rejects_a_buffer_that_is_too_small();
    test_format_status();
    test_parse_accepts_spec_examples();
    test_parse_rejects_bad_frames();
    test_parse_rejects_a_data_frame();
    test_parse_ignores_unknown_keys();
    test_parse_ignores_out_of_range_values();
    test_round_trip();

    printf("\n%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
