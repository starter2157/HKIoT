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
        { "LOCKED",   1,  152,   8, 0, 1, 0, 0, 0,  310, 55 },
        { "ALARM",    0,  -10,  92, 1, 1, 1, 0, 0,   -5, 40 },
        { "UNLOCKED", 1, 4000, 100, 1, 1, 1, 1, 1, -123, 100 },
        { "OPEN",     0,    0,   0, 0, 0, 0, 0, 0,    0,  0 },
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
        expect("state survived", strstr(payload, cases[i].state) != nullptr);
    }
}

static void test_esp32_accepts_stm32_status_and_events(void)
{
    char frame[PROTO_MAX_FRAME + 2];
    char type = 0;
    char payload[FRAME_MAX];
    proto_status_t st = {};
    st.fw = "0.2.0";
    st.uptime_s = 1423;
    st.ldr_th = 50;
    st.empty_cm10 = 250;

    printf("ESP32 accepts STM32 'S' and 'E' frames\n");

    proto_format_status(frame, sizeof(frame), &st);
    expect("status verified", frameVerify(frame, &type, payload, sizeof(payload)));
    expect("type is S", type == 'S');
    expect("carries the settings", strstr(payload, "ldr_th=50") != nullptr);

    st.test = true;
    st.latch = 1;
    st.lamp = 1;
    proto_format_status(frame, sizeof(frame), &st);
    expect("test-mode status verified", frameVerify(frame, &type, payload, sizeof(payload)));
    expect("carries the outputs", strstr(payload, ",test=1,latch=1,flag=0,buzz=0,led=0,lamp=1") != nullptr);

    const char *events[] = { "delivered", "tamper", "picked_up", "locked" };
    for (size_t i = 0; i < sizeof(events) / sizeof(events[0]); i++) {
        expect("event formatted", proto_format_event(frame, sizeof(frame), events[i]) > 0);
        expect("event verified", frameVerify(frame, &type, payload, sizeof(payload)));
        expect("type is E", type == 'E');
        expect("name survived", strstr(payload, events[i]) != nullptr);
    }
}

/** Everything the dashboard can send through the ESP32, the STM32 must accept. */
static void test_stm32_accepts_esp32_commands(void)
{
    struct {
        const char *body;
        bool unlock, lock, silence, cal, has_th;
        uint8_t th;
    } cases[] = {
        { ",unlock=1",            true,  false, false, false, false, 0 },
        { ",lock=1",              false, true,  false, false, false, 0 },
        { ",silence=1",           false, false, true,  false, false, 0 },
        { ",cal=1",               false, false, false, true,  false, 0 },
        { ",ldr_th=45",           false, false, false, false, true,  45 },
        { ",silence=1,unlock=1",  true,  false, true,  false, false, 0 },
    };

    printf("STM32 accepts ESP32 'C' frames\n");

    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        char        frame[FRAME_MAX + 2];
        proto_cmd_t cmd;

        int n = frameBuild('C', cases[i].body, frame, sizeof(frame));
        expect("ESP32 built it", n > 0);
        expect("STM32 parsed it", proto_parse_cmd(frame, &cmd) == PROTO_OK);
        expect("unlock", cmd.has_unlock == cases[i].unlock);
        expect("lock", cmd.has_lock == cases[i].lock);
        expect("silence", cmd.has_silence == cases[i].silence);
        expect("cal", cmd.has_cal == cases[i].cal);
        expect("threshold flag", cmd.has_ldr_th == cases[i].has_th);
        if (cases[i].has_th) {
            expect("threshold value", cmd.ldr_th == cases[i].th);
        }
    }
}

/** Both sides must compute the same checksum, or nothing works at all. */
static void test_checksums_agree(void)
{
    const char *samples[] = {
        "D,st=LOCKED,parcel=1,dist=15.2,light=8,door=0,lock=1,alarm=0,mute=0,hot=0,t=31.0,h=55",
        "S,fw=0.2.0,up=1423,ldr_th=50,empty=25.0",
        "E,ev=delivered",
        "C,unlock=1",
        "",
    };

    printf("checksums agree\n");
    for (size_t i = 0; i < sizeof(samples) / sizeof(samples[0]); i++) {
        size_t len = strlen(samples[i]);
        expect("same value",
               proto_checksum(samples[i], len) == frameChecksum(samples[i], len));
    }
}

/**
 * Test-mode commands as the bridge builds them from the dashboard's JSON:
 * onMqttMessage writes integers without a decimal point, so {"latch":0}
 * becomes ",latch=0" — a value the STM32 must accept.
 */
static void test_stm32_accepts_test_mode_commands(void)
{
    char        frame[FRAME_MAX + 2];
    proto_cmd_t cmd;

    printf("STM32 accepts test-mode 'C' frames\n");

    expect("built", frameBuild('C', ",test=1", frame, sizeof(frame)) > 0);
    expect("parsed", proto_parse_cmd(frame, &cmd) == PROTO_OK);
    expect("enter test mode", cmd.has_test && cmd.test);

    frameBuild('C', ",latch=0,flag=1,buzz=1,led=0,lamp=1", frame, sizeof(frame));
    expect("parsed outputs", proto_parse_cmd(frame, &cmd) == PROTO_OK);
    expect("latch=0", cmd.has_latch && !cmd.latch);
    expect("flag=1", cmd.has_flag && cmd.flag);
    expect("buzz=1", cmd.has_buzz && cmd.buzz);
    expect("led=0", cmd.has_led && !cmd.led);
    expect("lamp=1", cmd.has_lamp && cmd.lamp);

    frameBuild('C', ",test=0", frame, sizeof(frame));
    proto_parse_cmd(frame, &cmd);
    expect("leave test mode", cmd.has_test && !cmd.test);
}

/** A frame corrupted in transit must be rejected by the receiving side. */
static void test_corruption_is_caught_both_ways(void)
{
    proto_data_t d = { "LOCKED", 1, 152, 8, 0, 1, 0, 0, 0, 310, 55 };
    char         frame[PROTO_MAX_FRAME + 2];
    char         type = 0;
    char         payload[FRAME_MAX];
    proto_cmd_t  cmd;

    printf("corruption rejected\n");

    proto_format_data(frame, sizeof(frame), &d);
    frame[5] = (frame[5] == 'X') ? 'Y' : 'X';
    expect("ESP32 rejects a corrupted D frame",
           !frameVerify(frame, &type, payload, sizeof(payload)));

    char cframe[FRAME_MAX + 2];
    frameBuild('C', ",unlock=1", cframe, sizeof(cframe));
    cframe[4] = (cframe[4] == 'X') ? 'Y' : 'X';
    expect("STM32 rejects a corrupted C frame",
           proto_parse_cmd(cframe, &cmd) != PROTO_OK);
}

int main(void)
{
    test_esp32_accepts_stm32_data_frames();
    test_esp32_accepts_stm32_status_and_events();
    test_stm32_accepts_esp32_commands();
    test_stm32_accepts_test_mode_commands();
    test_checksums_agree();
    test_corruption_is_caught_both_ways();

    printf("\n%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
