/**
 * Host-side tests for proto.c.
 *
 * proto.c has no HAL or FreeRTOS dependency, so the frame format can be checked
 * on a laptop in milliseconds instead of on hardware. Run with `make -C tests`.
 *
 * The expected frames are the examples printed in docs/PROTOCOL.md, checksums
 * included, so the document and the code cannot drift apart.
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

static void test_checksum(void)
{
    printf("checksum\n");
    expect_int("spec example C", proto_checksum("C,unlock=1", 10), 0x73);
    expect_int("empty payload", proto_checksum("", 0), 0x00);
}

/* ---- data frames ------------------------------------------------------- */

static void test_data_frame_matches_spec(void)
{
    proto_data_t d = {
        .state = "LOCKED", .parcel = 1, .dist_cm10 = 152, .light = 8,
        .door = 0, .lock = 1, .alarm = 0, .mute = 0, .hot = 0,
        .temp_c10 = 310, .humidity = 55,
    };
    char out[PROTO_MAX_FRAME + 2];
    int  n;

    printf("data frame\n");
    n = proto_format_data(out, sizeof(out), &d);
    expect_str("spec example, parcel waiting", out,
               "#D,st=LOCKED,parcel=1,dist=15.2,light=8,door=0,lock=1,"
               "alarm=0,mute=0,hot=0,t=31.0,h=55*11\n");
    expect_int("length matches strlen", n, (long)strlen(out));
}

static void test_data_frame_alarm_and_negatives(void)
{
    /* No echo, door forced, and a temperature just below zero: the sign must
       stay on the whole number so -0.5 never renders as 0.-5. */
    proto_data_t d = {
        .state = "ALARM", .parcel = 0, .dist_cm10 = -10, .light = 92,
        .door = 1, .lock = 1, .alarm = 1, .mute = 0, .hot = 0,
        .temp_c10 = -5, .humidity = 40,
    };
    char out[PROTO_MAX_FRAME + 2];

    printf("data frame, alarm\n");
    proto_format_data(out, sizeof(out), &d);
    expect_str("spec example, tamper", out,
               "#D,st=ALARM,parcel=0,dist=-1.0,light=92,door=1,lock=1,"
               "alarm=1,mute=0,hot=0,t=-0.5,h=40*7E\n");
}

static void test_flags_are_normalised(void)
{
    /* Any non-zero flag renders as 1; the dashboard only understands 0 and 1. */
    proto_data_t d = { .state = "OPEN", .parcel = 7, .door = 200, .hot = 3 };
    char out[PROTO_MAX_FRAME + 2];

    printf("flag normalisation\n");
    proto_format_data(out, sizeof(out), &d);
    expect_true("parcel=1", strstr(out, "parcel=1,") != NULL);
    expect_true("door=1", strstr(out, "door=1,") != NULL);
    expect_true("hot=1", strstr(out, "hot=1,") != NULL);
}

static void test_longest_data_frame_fits(void)
{
    proto_data_t d = {
        .state = "UNLOCKED", .parcel = 1, .dist_cm10 = -32000, .light = 100,
        .door = 1, .lock = 1, .alarm = 1, .mute = 1, .hot = 1,
        .temp_c10 = -32000, .humidity = -32000,
    };
    char out[PROTO_MAX_FRAME + 2];

    printf("worst-case length\n");
    expect_true("fits in PROTO_MAX_FRAME", proto_format_data(out, sizeof(out), &d) > 0);
}

static void test_format_rejects_a_small_buffer(void)
{
    proto_data_t d = { .state = "LOCKED" };
    char small[8];

    printf("buffer bounds\n");
    expect_int("returns -1", proto_format_data(small, sizeof(small), &d), -1);
}

/* ---- status and event frames ------------------------------------------- */

static void test_status_frame_matches_spec(void)
{
    proto_status_t st = { .fw = "0.2.0", .uptime_s = 1423, .ldr_th = 50,
                          .empty_cm10 = 250 };
    char out[PROTO_MAX_FRAME + 2];

    printf("status frame\n");
    proto_format_status(out, sizeof(out), &st);
    expect_str("spec example", out, "#S,fw=0.2.0,up=1423,ldr_th=50,empty=25.0*21\n");
}

static void test_status_frame_in_test_mode(void)
{
    proto_status_t st = { .fw = "0.2.1", .uptime_s = 60, .ldr_th = 50,
                          .empty_cm10 = 250, .test = true,
                          .latch = 1, .flag = 0, .buzz = 1, .led = 0, .lamp = 1 };
    proto_status_t worst = { .fw = "10.20.30", .uptime_s = 4294967295u, .ldr_th = 100,
                             .empty_cm10 = -32000, .test = true,
                             .latch = 1, .flag = 1, .buzz = 1, .led = 1, .lamp = 1 };
    char out[PROTO_MAX_FRAME + 2];

    printf("status frame in test mode\n");
    expect_true("formats", proto_format_status(out, sizeof(out), &st) > 0);
    expect_true("carries every output",
                strstr(out, ",empty=25.0,test=1,latch=1,flag=0,buzz=1,led=0,lamp=1*") != NULL);
    expect_true("worst case fits", proto_format_status(out, sizeof(out), &worst) > 0);
}

static void test_event_frame(void)
{
    char out[PROTO_MAX_FRAME + 2];

    printf("event frame\n");
    proto_format_event(out, sizeof(out), "delivered");
    expect_str("spec example", out, "#E,ev=delivered*23\n");

    expect_int("refuses a comma", proto_format_event(out, sizeof(out), "a,b"), -1);
    expect_int("refuses a star", proto_format_event(out, sizeof(out), "a*b"), -1);
    expect_int("refuses capitals", proto_format_event(out, sizeof(out), "Tamper"), -1);
    expect_int("refuses empty", proto_format_event(out, sizeof(out), ""), -1);
    expect_int("refuses NULL", proto_format_event(out, sizeof(out), NULL), -1);
    expect_int("refuses overlong",
               proto_format_event(out, sizeof(out), "abcdefghijklmnopqrstuvwxy"), -1);
}

/* ---- command parsing --------------------------------------------------- */

static void test_parse_spec_commands(void)
{
    proto_cmd_t c;

    printf("commands\n");
    expect_int("unlock", proto_parse_cmd("#C,unlock=1*73\n", &c), PROTO_OK);
    expect_true("unlock flag", c.has_unlock && !c.has_lock && !c.has_silence);

    expect_int("silence", proto_parse_cmd("#C,silence=1*18", &c), PROTO_OK);
    expect_true("silence flag", c.has_silence);

    expect_int("threshold", proto_parse_cmd("#C,ldr_th=45*6A", &c), PROTO_OK);
    expect_true("threshold value", c.has_ldr_th && c.ldr_th == 45);

    expect_int("calibrate", proto_parse_cmd("#C,cal=1*0D", &c), PROTO_OK);
    expect_true("cal flag", c.has_cal);

    expect_int("lock", proto_parse_cmd("#C,lock=1*68", &c), PROTO_OK);
    expect_true("lock flag", c.has_lock);
}

/** Build a valid command frame around @p body, for out-of-spec inputs. */
static const char *frame_of(const char *body)
{
    static char frame[PROTO_MAX_FRAME + 2];

    snprintf(frame, sizeof(frame), "#%s*%02X", body, proto_checksum(body, strlen(body)));
    return frame;
}

static void test_parse_rejects_bad_values(void)
{
    proto_cmd_t c;

    printf("command values\n");
    proto_parse_cmd(frame_of("C,unlock=0"), &c);
    expect_true("unlock=0 is not an unlock", !c.has_unlock);
    proto_parse_cmd(frame_of("C,unlock=yes"), &c);
    expect_true("unlock=yes is not an unlock", !c.has_unlock);
    proto_parse_cmd(frame_of("C,ldr_th=101"), &c);
    expect_true("threshold over 100 dropped", !c.has_ldr_th);
    proto_parse_cmd(frame_of("C,ldr_th=-1"), &c);
    expect_true("negative threshold dropped", !c.has_ldr_th);
}

static void test_parse_test_commands(void)
{
    proto_cmd_t c;

    printf("test-mode commands\n");
    expect_int("test=1", proto_parse_cmd(frame_of("C,test=1"), &c), PROTO_OK);
    expect_true("enters", c.has_test && c.test);
    proto_parse_cmd(frame_of("C,test=0"), &c);
    expect_true("leaves", c.has_test && !c.test);

    proto_parse_cmd(frame_of("C,latch=0"), &c);
    expect_true("latch=0", c.has_latch && !c.latch);
    proto_parse_cmd(frame_of("C,flag=1"), &c);
    expect_true("flag=1", c.has_flag && c.flag);
    proto_parse_cmd(frame_of("C,buzz=1"), &c);
    expect_true("buzz=1", c.has_buzz && c.buzz);
    proto_parse_cmd(frame_of("C,led=0"), &c);
    expect_true("led=0", c.has_led && !c.led);
    proto_parse_cmd(frame_of("C,lamp=1"), &c);
    expect_true("lamp=1", c.has_lamp && c.lamp);

    proto_parse_cmd(frame_of("C,buzz=2"), &c);
    expect_true("buzz=2 dropped", !c.has_buzz);
    proto_parse_cmd(frame_of("C,led=on"), &c);
    expect_true("led=on dropped", !c.has_led);
    proto_parse_cmd(frame_of("C,test=1,lamp=0"), &c);
    expect_true("two keys in one frame", c.has_test && c.test && c.has_lamp && !c.lamp);
    proto_parse_cmd(frame_of("C,unlock=1"), &c);
    expect_true("other commands carry no test fields",
                !c.has_test && !c.has_latch && !c.has_flag && !c.has_buzz
                && !c.has_led && !c.has_lamp);
}

static void test_parse_ignores_unknown_keys(void)
{
    proto_cmd_t c;

    printf("forward compatibility\n");
    expect_int("still accepted", proto_parse_cmd(frame_of("C,future=42,unlock=1"), &c),
               PROTO_OK);
    expect_true("known key survived", c.has_unlock);
}

static void test_parse_rejects_bad_frames(void)
{
    proto_cmd_t c;
    char        frame[PROTO_MAX_FRAME + 2];
    proto_data_t d = { .state = "LOCKED" };

    printf("framing\n");
    expect_int("wrong checksum", proto_parse_cmd("#C,unlock=1*74", &c), PROTO_ERR_CHECKSUM);
    expect_int("no leading hash", proto_parse_cmd("C,unlock=1*73", &c), PROTO_ERR_FRAMING);
    expect_int("no star", proto_parse_cmd("#C,unlock=1", &c), PROTO_ERR_FRAMING);
    expect_int("truncated checksum", proto_parse_cmd("#C,unlock=1*7", &c), PROTO_ERR_FRAMING);
    expect_int("non-hex checksum", proto_parse_cmd("#C,unlock=1*ZZ", &c), PROTO_ERR_FRAMING);
    expect_int("null frame", proto_parse_cmd(NULL, &c), PROTO_ERR_FRAMING);

    proto_format_data(frame, sizeof(frame), &d);
    expect_int("a D frame is not a command", proto_parse_cmd(frame, &c), PROTO_ERR_TYPE);
}

int main(void)
{
    test_checksum();
    test_data_frame_matches_spec();
    test_data_frame_alarm_and_negatives();
    test_flags_are_normalised();
    test_longest_data_frame_fits();
    test_format_rejects_a_small_buffer();
    test_status_frame_matches_spec();
    test_status_frame_in_test_mode();
    test_event_frame();
    test_parse_spec_commands();
    test_parse_rejects_bad_values();
    test_parse_test_commands();
    test_parse_ignores_unknown_keys();
    test_parse_rejects_bad_frames();

    printf("\n%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
