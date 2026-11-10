/**
 * Cross-implementation tests.
 *
 * The STM32 (proto.c) and the ESP32 (frame.cpp) implement the same document
 * twice, in two languages. That is exactly the situation where the two drift
 * apart and nobody notices until the boards are wired together and nothing
 * works. These tests feed each implementation's output to the other.
 */
extern "C" {
#include "proto.h"
}
#include "frame.h"

#include <stdio.h>
#include <string.h>

static int checks = 0;
static int failures = 0;

static void expect(const char *what, bool cond)
{
    checks++;
    if (!cond) {
        failures++;
        printf("  FAIL %s\n", what);
    }
}

/** Everything the STM32 sends, the ESP32 must accept. */
static void test_esp32_accepts_stm32_data_frames(void)
{
    const proto_data_t cases[] = {
        { 245, 61, 12, -6, 3, 0, 1 },
        { -123, 100, 1800, -1800, 999, 1, 1 },
        { 0, 0, 0, 0, 0, 0, 0 },
        { -5, 7, -6, -99, 5, 1, 0 },
    };

    printf("ESP32 accepts STM32 'D' frames\n");

    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        char frame[PROTO_MAX_FRAME + 2];
        char type = 0;
        char payload[FRAME_MAX];

        int n = proto_format_data(frame, sizeof(frame), &cases[i]);
        expect("STM32 formatted it", n > 0);
        expect("ESP32 verified it",
               frameVerify(frame, &type, payload, sizeof(payload)));
        expect("type survived", type == 'D');
        expect("payload is not empty", payload[0] == ',');
    }
}

static void test_esp32_accepts_stm32_status_frames(void)
{
    char frame[PROTO_MAX_FRAME + 2];
    char type = 0;
    char payload[FRAME_MAX];

    printf("ESP32 accepts STM32 'S' frames\n");
    proto_format_status(frame, sizeof(frame), "0.1.0", 1423);

    expect("verified", frameVerify(frame, &type, payload, sizeof(payload)));
    expect("type is S", type == 'S');
    expect("carries the fields", strstr(payload, "fw=0.1.0") != nullptr);
}

/** Everything the ESP32 sends, the STM32 must accept. */
static void test_stm32_accepts_esp32_commands(void)
{
    struct {
        const char  *body;
        bool         wantRelay;
        uint8_t      relay;
        bool         wantMode;
        proto_mode_t mode;
        bool         wantSp;
        int16_t      sp;
    } cases[] = {
        { ",relay=1",                 true, 1, false, PROTO_MODE_AUTO,  false, 0 },
        { ",relay=0,mode=manual",     true, 0, true,  PROTO_MODE_MANUAL, false, 0 },
        { ",mode=auto,sp=28.0",      false, 0, true,  PROTO_MODE_AUTO,  true, 280 },
        { ",sp=-5.5",                false, 0, false, PROTO_MODE_AUTO,  true, -55 },
    };

    printf("STM32 accepts ESP32 'C' frames\n");

    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        char        frame[FRAME_MAX + 2];
        proto_cmd_t cmd;

        int n = frameBuild('C', cases[i].body, frame, sizeof(frame));
        expect("ESP32 built it", n > 0);
        expect("STM32 parsed it", proto_parse_cmd(frame, &cmd) == PROTO_OK);

        expect("relay flag", cmd.has_relay == cases[i].wantRelay);
        if (cases[i].wantRelay) {
            expect("relay value", cmd.relay == cases[i].relay);
        }
        expect("mode flag", cmd.has_mode == cases[i].wantMode);
        if (cases[i].wantMode) {
            expect("mode value", cmd.mode == cases[i].mode);
        }
        expect("setpoint flag", cmd.has_sp == cases[i].wantSp);
        if (cases[i].wantSp) {
            expect("setpoint value", cmd.sp_c10 == cases[i].sp);
        }
    }
}

/** Both sides must compute the same checksum, or nothing works at all. */
static void test_checksums_agree(void)
{
    const char *samples[] = {
        "D,t=24.5,h=61,pitch=1.2,roll=-0.6,vib=0.03,alarm=0,relay=1",
        "C,relay=1,mode=manual",
        "S,fw=0.1.0,up=1423",
        "",
        "C",
    };

    printf("checksums agree\n");
    for (size_t i = 0; i < sizeof(samples) / sizeof(samples[0]); i++) {
        size_t len = strlen(samples[i]);
        expect("same value",
               proto_checksum(samples[i], len) == frameChecksum(samples[i], len));
    }
}

/** A frame corrupted in transit must be rejected by the receiving side. */
static void test_corruption_is_caught_both_ways(void)
{
    proto_data_t d = { 245, 61, 12, -6, 3, 0, 1 };
    char         frame[PROTO_MAX_FRAME + 2];
    char         type = 0;
    char         payload[FRAME_MAX];
    proto_cmd_t  cmd;

    printf("corruption rejected\n");

    proto_format_data(frame, sizeof(frame), &d);
    frame[5] = (frame[5] == 'X') ? 'Y' : 'X';     /* flip a payload byte */
    expect("ESP32 rejects a corrupted D frame",
           !frameVerify(frame, &type, payload, sizeof(payload)));

    char cframe[FRAME_MAX + 2];
    frameBuild('C', ",relay=1", cframe, sizeof(cframe));
    cframe[4] = (cframe[4] == 'X') ? 'Y' : 'X';
    expect("STM32 rejects a corrupted C frame",
           proto_parse_cmd(cframe, &cmd) != PROTO_OK);
}

int main(void)
{
    test_esp32_accepts_stm32_data_frames();
    test_esp32_accepts_stm32_status_frames();
    test_stm32_accepts_esp32_commands();
    test_checksums_agree();
    test_corruption_is_caught_both_ways();

    printf("\n%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
