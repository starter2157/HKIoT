/**
 * Host-side tests for parcel.c — the parcel box's decisions.
 *
 * Each test is one beat of the demo, or one way it could go wrong in front of
 * the graders: a delivery mistaken for a break-in, an alarm that stops by
 * itself, a box that will not relock. Time is simulated by calling
 * parcel_update PARCEL_HZ times per second.
 */
#include "parcel.h"

#include <stdio.h>
#include <string.h>

static int checks = 0;
static int failures = 0;

static void expect(const char *what, int cond)
{
    checks++;
    if (!cond) {
        failures++;
        printf("  FAIL %s\n", what);
    }
}

/* Scene: a box 25 cm deep, dark inside when shut. */
#define EMPTY_CM10   250
#define PARCEL_CM10  150
#define DARK         10
#define BRIGHT       90

/* Everything that happened during a run, so a test can ask about it after. */
typedef struct {
    const char *events[64];
    int         n;
    int         buzzer_on, buzzer_off;
    int         beacon_on, beacon_off;
    parcel_output_t last;
} trace_t;

static parcel_input_t scene(int16_t dist, uint8_t light)
{
    parcel_input_t in = {
        .dist_cm10 = dist, .light = light,
        .have_temp = true, .temp_c10 = 300, .humidity = 55,
    };
    return in;
}

static void run(parcel_t *p, parcel_input_t in, uint32_t ms, trace_t *t)
{
    uint32_t    ticks = PARCEL_TICKS(ms);
    const char *ev;

    for (uint32_t i = 0; i < ticks; i++) {
        parcel_output_t out;

        parcel_update(p, &in, &out);
        while ((ev = parcel_next_event(p)) != NULL) {
            if (t->n < 64) {
                t->events[t->n++] = ev;
            }
        }
        out.buzzer ? t->buzzer_on++ : t->buzzer_off++;
        out.beacon ? t->beacon_on++ : t->beacon_off++;
        t->last = out;
    }
}

static int saw(const trace_t *t, const char *ev)
{
    for (int i = 0; i < t->n; i++) {
        if (strcmp(t->events[i], ev) == 0) {
            return 1;
        }
    }
    return 0;
}

static int count_of(const trace_t *t, const char *ev)
{
    int n = 0;
    for (int i = 0; i < t->n; i++) {
        n += strcmp(t->events[i], ev) == 0;
    }
    return n;
}

static void command(parcel_t *p, const char *what, uint8_t value)
{
    proto_cmd_t c;

    memset(&c, 0, sizeof(c));
    if (strcmp(what, "unlock") == 0)  c.has_unlock = true;
    if (strcmp(what, "lock") == 0)    c.has_lock = true;
    if (strcmp(what, "silence") == 0) c.has_silence = true;
    if (strcmp(what, "cal") == 0)     c.has_cal = true;
    if (strcmp(what, "ldr_th") == 0) { c.has_ldr_th = true; c.ldr_th = value; }
    if (strcmp(what, "test") == 0)  { c.has_test = true;  c.test = value != 0; }
    if (strcmp(what, "latch") == 0) { c.has_latch = true; c.latch = value != 0; }
    if (strcmp(what, "flag") == 0)  { c.has_flag = true;  c.flag = value != 0; }
    if (strcmp(what, "buzz") == 0)  { c.has_buzz = true;  c.buzz = value != 0; }
    if (strcmp(what, "led") == 0)   { c.has_led = true;   c.led = value != 0; }
    if (strcmp(what, "lamp") == 0)  { c.has_lamp = true;  c.lamp = value != 0; }
    parcel_apply_cmd(p, &c);
}

/** A box that has booted, calibrated and armed itself, with the log cleared. */
static void armed(parcel_t *p)
{
    trace_t t = {0};

    parcel_init(p);
    run(p, scene(EMPTY_CM10, DARK), 4000, &t);
}

static void armed_with_parcel(parcel_t *p)
{
    trace_t t = {0};

    armed(p);
    run(p, scene(PARCEL_CM10, DARK), 2000, &t);
}

/* ---- boot ----------------------------------------------------------------- */

static void test_boot_calibrates_and_arms(void)
{
    parcel_t p;
    trace_t  t = {0};

    printf("boot\n");
    parcel_init(&p);
    expect("starts unarmed", p.state == PARCEL_OPEN);
    run(&p, scene(EMPTY_CM10, DARK), 4000, &t);

    expect("calibrated", saw(&t, "calibrated") && p.empty_cm10 == EMPTY_CM10);
    expect("arms itself", p.state == PARCEL_LOCKED && saw(&t, "locked"));
    expect("latch engaged", t.last.latch_locked);
    expect("status LED lit", t.last.led);
    expect("asks for a status frame", p.config_changed);
}

static void test_boot_with_door_open_is_not_a_break_in(void)
{
    parcel_t p;
    trace_t  t = {0};

    printf("boot, door open\n");
    parcel_init(&p);
    run(&p, scene(EMPTY_CM10, BRIGHT), 3000, &t);
    expect("no tamper while the door was never shut", !saw(&t, "tamper"));
    expect("waits, unarmed", p.state == PARCEL_OPEN);

    run(&p, scene(EMPTY_CM10, DARK), 4000, &t);
    expect("arms once shut", p.state == PARCEL_LOCKED);
}

/* ---- delivery ------------------------------------------------------------- */

static void test_delivery_through_the_slot_is_not_tamper(void)
{
    parcel_t p;
    trace_t  t = {0};

    printf("delivery\n");
    armed(&p);

    /* The flap lets light in for half a second as the parcel goes through. */
    run(&p, scene(EMPTY_CM10, BRIGHT), 500, &t);
    run(&p, scene(PARCEL_CM10, DARK), 2000, &t);

    expect("no alarm", !saw(&t, "tamper") && p.state == PARCEL_LOCKED);
    expect("delivered", saw(&t, "delivered") && p.parcel);
    expect("flag up", t.last.flag_up);
    expect("chirped", t.buzzer_on > 0 && t.buzzer_on <= (int)PARCEL_TICKS(300));
}

static void test_parcel_detection_has_hysteresis(void)
{
    parcel_t p;
    trace_t  t = {0};

    printf("parcel hysteresis\n");
    armed(&p);

    run(&p, scene(EMPTY_CM10 - PARCEL_MARGIN_CM10 - 5, DARK), 1000, &t);
    expect("a small parcel counts", p.parcel);

    run(&p, scene(EMPTY_CM10 - PARCEL_MARGIN_CM10 / 2 - 3, DARK), 2000, &t);
    expect("wobble near the edge does not clear it", p.parcel);

    run(&p, scene(EMPTY_CM10 - 5, DARK), 1000, &t);
    expect("clears once well back", !p.parcel && saw(&t, "picked_up"));
}

static void test_missing_readings_change_nothing(void)
{
    parcel_t     p;
    trace_t      t = {0};
    proto_data_t d;

    printf("missing readings\n");
    armed_with_parcel(&p);
    run(&p, scene(-1, DARK), 3000, &t);

    expect("parcel kept", p.parcel && !saw(&t, "picked_up"));
    parcel_snapshot(&p, &d);
    expect("stale distance reported as none", d.dist_cm10 < 0);
}

/* ---- tampering ------------------------------------------------------------ */

static void test_forced_door_raises_the_alarm(void)
{
    parcel_t p;
    trace_t  t = {0};

    printf("forced door\n");
    armed(&p);
    run(&p, scene(EMPTY_CM10, BRIGHT), 3000, &t);

    expect("tamper", saw(&t, "tamper") && p.state == PARCEL_ALARM);
    expect("buzzer pulses", t.buzzer_on > 0 && t.buzzer_off > 0);
    expect("beacon flashes", t.beacon_on > 0 && t.beacon_off > 0);
}

static void test_alarm_outlasts_a_shut_door(void)
{
    parcel_t p;
    trace_t  t = {0};

    printf("alarm persists\n");
    armed(&p);
    run(&p, scene(EMPTY_CM10, BRIGHT), 2000, &t);
    memset(&t, 0, sizeof(t));
    run(&p, scene(EMPTY_CM10, DARK), 6000, &t);

    expect("still alarming", p.state == PARCEL_ALARM && t.buzzer_on > 0);
}

static void test_silence_then_rearm(void)
{
    parcel_t     p;
    trace_t      t = {0};
    proto_data_t d;

    printf("silence and re-arm\n");
    armed(&p);
    run(&p, scene(EMPTY_CM10, BRIGHT), 2000, &t);

    command(&p, "silence", 0);
    memset(&t, 0, sizeof(t));
    run(&p, scene(EMPTY_CM10, BRIGHT), 1000, &t);
    expect("quiet", t.buzzer_on == 0);
    expect("lamp steady, door still open", t.beacon_on > 0 && t.beacon_off == 0);
    parcel_snapshot(&p, &d);
    expect("reported as muted", d.alarm == 1 && d.mute == 1);

    run(&p, scene(EMPTY_CM10, DARK), 4000, &t);
    expect("re-armed after the door shuts", p.state == PARCEL_LOCKED && saw(&t, "locked"));
}

static void test_local_button_silences_once(void)
{
    parcel_t       p;
    trace_t        t = {0};
    parcel_input_t in;

    printf("local button\n");
    armed(&p);
    run(&p, scene(EMPTY_CM10, BRIGHT), 2000, &t);

    in = scene(EMPTY_CM10, BRIGHT);
    in.button = true;
    memset(&t, 0, sizeof(t));
    run(&p, in, 2000, &t);                 /* held for two seconds */

    expect("silenced", p.silenced && t.buzzer_on == 0);
    expect("one event for one press", count_of(&t, "silenced") == 1);
}

/* ---- the owner ------------------------------------------------------------ */

static void test_unlock_collect_and_relock(void)
{
    parcel_t p;
    trace_t  t = {0};

    printf("collect a parcel\n");
    armed_with_parcel(&p);

    command(&p, "unlock", 0);
    run(&p, scene(PARCEL_CM10, DARK), 500, &t);
    expect("unlocked", p.state == PARCEL_UNLOCKED && !t.last.latch_locked);

    /* Door open, hand in the beam, parcel lifted out. */
    run(&p, scene(EMPTY_CM10, BRIGHT), 2000, &t);
    run(&p, scene(80, BRIGHT), 1000, &t);
    expect("opened, no alarm", saw(&t, "opened") && !saw(&t, "tamper"));
    expect("not judged with the door open", p.parcel);

    run(&p, scene(EMPTY_CM10, DARK), 4000, &t);
    expect("picked up once shut", saw(&t, "picked_up") && !t.last.flag_up);
    expect("relocked by itself", p.state == PARCEL_LOCKED && t.last.latch_locked);
}

static void test_lamp_lights_while_door_open(void)
{
    parcel_t p;
    trace_t  t = {0};

    printf("lamp follows the door\n");
    armed_with_parcel(&p);
    expect("dark while shut", !t.last.beacon);

    command(&p, "unlock", 0);
    run(&p, scene(PARCEL_CM10, BRIGHT), 2000, &t);
    expect("door seen open", p.state == PARCEL_OPEN);

    memset(&t, 0, sizeof(t));
    run(&p, scene(PARCEL_CM10, BRIGHT), 2000, &t);
    expect("lamp steady while open", t.beacon_on > 0 && t.beacon_off == 0);

    memset(&t, 0, sizeof(t));
    run(&p, scene(PARCEL_CM10, DARK), 1000, &t);
    expect("lamp off once shut", !t.last.beacon);
}

static void test_unlock_window_expires(void)
{
    parcel_t p;
    trace_t  t = {0};

    printf("unlock window\n");
    armed(&p);
    command(&p, "unlock", 0);
    run(&p, scene(EMPTY_CM10, DARK), PARCEL_UNLOCK_WINDOW_MS - 1000, &t);
    expect("still unlocked just before", p.state == PARCEL_UNLOCKED);
    run(&p, scene(EMPTY_CM10, DARK), 2000, &t);
    expect("relocked after the window", p.state == PARCEL_LOCKED && saw(&t, "locked"));
}

static void test_lock_command(void)
{
    parcel_t p;
    trace_t  t = {0};

    printf("lock command\n");
    armed(&p);
    command(&p, "unlock", 0);
    command(&p, "lock", 0);
    expect("locks a released latch", p.state == PARCEL_LOCKED);

    command(&p, "unlock", 0);
    run(&p, scene(EMPTY_CM10, BRIGHT), 2000, &t);
    command(&p, "lock", 0);
    expect("cannot latch an open door", p.state == PARCEL_OPEN);
}

static void test_unlock_during_alarm(void)
{
    parcel_t p;
    trace_t  t = {0};

    printf("unlock during alarm\n");
    armed(&p);
    run(&p, scene(EMPTY_CM10, BRIGHT), 2000, &t);

    command(&p, "unlock", 0);
    memset(&t, 0, sizeof(t));
    run(&p, scene(EMPTY_CM10, BRIGHT), 1000, &t);
    expect("stood down to open", p.state == PARCEL_OPEN && t.buzzer_on == 0);

    run(&p, scene(EMPTY_CM10, DARK), 4000, &t);
    expect("relocks once shut", p.state == PARCEL_LOCKED);
}

/* ---- settings and temperature -------------------------------------------- */

static void test_light_threshold_command(void)
{
    parcel_t p;
    trace_t  t = {0};

    printf("light threshold\n");
    armed(&p);
    command(&p, "ldr_th", 95);
    expect("applied", p.ldr_th == 95 && p.config_changed);

    run(&p, scene(EMPTY_CM10, BRIGHT), 3000, &t);
    expect("90% no longer counts as open", p.state == PARCEL_LOCKED);
}

static void test_recalibrate_command(void)
{
    parcel_t p;
    trace_t  t = {0};

    printf("recalibrate\n");
    armed(&p);
    p.config_changed = false;
    command(&p, "cal", 0);
    run(&p, scene(200, DARK), 2000, &t);

    expect("new empty distance", p.empty_cm10 == 200 && saw(&t, "calibrated"));
    expect("asks for a status frame", p.config_changed);
}

static void test_hot_with_hysteresis(void)
{
    parcel_t       p;
    trace_t        t = {0};
    parcel_input_t in;

    printf("temperature\n");
    armed(&p);
    in = scene(EMPTY_CM10, DARK);

    in.temp_c10 = PARCEL_HOT_C10 + 10;
    run(&p, in, 500, &t);
    expect("hot", p.hot && count_of(&t, "hot") == 1);

    in.temp_c10 = PARCEL_HOT_C10 - 5;
    run(&p, in, 500, &t);
    expect("still hot inside the band", p.hot);

    in.temp_c10 = PARCEL_HOT_C10 - PARCEL_HOT_HYST_C10 - 5;
    run(&p, in, 500, &t);
    expect("cooled", !p.hot);

    in.temp_c10 = PARCEL_HOT_C10 + 10;
    run(&p, in, 500, &t);
    expect("warns again", count_of(&t, "hot") == 2);
}

/* ---- test mode ------------------------------------------------------------ */

static void test_test_mode_drives_each_output(void)
{
    parcel_t p;
    trace_t  t = {0};

    printf("test mode: each output\n");
    armed(&p);
    p.config_changed = false;
    command(&p, "test", 1);
    run(&p, scene(EMPTY_CM10, DARK), 100, &t);
    expect("announced", saw(&t, "test_start"));
    expect("in test mode", p.test);
    expect("latch starts where it was", t.last.latch_locked);
    expect("everything else starts off",
           !t.last.flag_up && !t.last.buzzer && !t.last.led && !t.last.beacon);
    expect("asks for a status frame", p.config_changed);

    command(&p, "latch", 0);
    command(&p, "flag", 1);
    command(&p, "buzz", 1);
    command(&p, "led", 1);
    command(&p, "lamp", 1);
    t = (trace_t){0};
    run(&p, scene(EMPTY_CM10, DARK), 1000, &t);
    expect("latch opens", !t.last.latch_locked);
    expect("flag rises", t.last.flag_up);
    expect("buzzer holds on", t.buzzer_off == 0 && t.buzzer_on > 0);
    expect("LED on", t.last.led);
    expect("lamp holds on", t.beacon_off == 0 && t.beacon_on > 0);

    command(&p, "buzz", 0);
    command(&p, "lamp", 0);
    t = (trace_t){0};
    run(&p, scene(EMPTY_CM10, DARK), 500, &t);
    expect("buzzer off again", t.buzzer_on == 0);
    expect("lamp off again", t.beacon_on == 0);
}

static void test_test_mode_pauses_the_logic(void)
{
    parcel_t     p;
    trace_t      t = {0};
    proto_data_t d;

    printf("test mode: logic paused\n");
    armed(&p);
    command(&p, "test", 1);
    run(&p, scene(PARCEL_CM10, BRIGHT), 3000, &t);
    expect("an open lid is not tamper", !saw(&t, "tamper") && p.test);
    run(&p, scene(PARCEL_CM10, DARK), 3000, &t);
    expect("an object is not a delivery", !saw(&t, "delivered") && !p.parcel);

    command(&p, "unlock", 0);
    command(&p, "silence", 0);
    run(&p, scene(EMPTY_CM10, BRIGHT), 2000, &t);
    expect("unlock ignored", !saw(&t, "unlocked"));

    parcel_snapshot(&p, &d);
    expect("reports TEST", strcmp(d.state, "TEST") == 0);
    expect("sensors still live", d.dist_cm10 == EMPTY_CM10 && d.light == BRIGHT && d.door == 1);
    expect("no alarm reported", d.alarm == 0 && d.mute == 0);
}

static void test_outputs_ignored_outside_test_mode(void)
{
    parcel_t p;
    trace_t  t = {0};

    printf("test mode: outputs need it\n");
    armed(&p);
    command(&p, "latch", 0);
    command(&p, "buzz", 1);
    run(&p, scene(EMPTY_CM10, DARK), 500, &t);
    expect("latch stays locked", t.last.latch_locked && p.state == PARCEL_LOCKED);
    expect("buzzer stays quiet", t.buzzer_on == 0);
}

static void test_leaving_test_mode_rearms(void)
{
    parcel_t p;
    trace_t  t = {0};

    printf("test mode: leaving\n");
    armed(&p);
    command(&p, "test", 1);
    command(&p, "latch", 0);
    command(&p, "buzz", 1);
    run(&p, scene(EMPTY_CM10, BRIGHT), 2000, &t);

    command(&p, "test", 0);
    t = (trace_t){0};
    run(&p, scene(EMPTY_CM10, BRIGHT), 1000, &t);
    expect("announced", saw(&t, "test_end") && !p.test);
    expect("back to automatic, door open", p.state == PARCEL_OPEN);
    expect("buzzer released", t.buzzer_on == 0);
    expect("no tamper for the open lid", !saw(&t, "tamper"));

    run(&p, scene(EMPTY_CM10, DARK), 4000, &t);
    expect("relocks once shut", p.state == PARCEL_LOCKED && t.last.latch_locked);
}

static void test_test_mode_times_out(void)
{
    parcel_t p;
    trace_t  t = {0};

    printf("test mode: timeout\n");
    armed(&p);
    command(&p, "test", 1);
    run(&p, scene(EMPTY_CM10, DARK), PARCEL_TEST_TIMEOUT_MS - 1000, &t);
    command(&p, "led", 1);   /* any test command restarts the clock */
    run(&p, scene(EMPTY_CM10, DARK), PARCEL_TEST_TIMEOUT_MS - 1000, &t);
    expect("still testing while in use", p.test);
    run(&p, scene(EMPTY_CM10, DARK), 2000, &t);
    expect("ends by itself", !p.test && saw(&t, "test_end"));
}

/* ---- what reaches the wire ----------------------------------------------- */

static void test_every_event_name_fits_an_event_frame(void)
{
    /* parcel.c names events; proto.c refuses names with anything but [a-z_].
       A name that slipped through would vanish silently on the box. */
    static const char *names[] = {
        "delivered", "picked_up", "tamper", "unlocked", "opened",
        "locked", "silenced", "hot", "calibrated", "test_start", "test_end",
    };
    char frame[PROTO_MAX_FRAME + 2];

    printf("event names\n");
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        expect(names[i], proto_format_event(frame, sizeof(frame), names[i]) > 0);
    }
}

static void test_snapshot_fits_a_frame(void)
{
    parcel_t     p;
    proto_data_t d;
    char         frame[PROTO_MAX_FRAME + 2];

    printf("snapshot\n");
    armed_with_parcel(&p);
    parcel_snapshot(&p, &d);

    expect("state", strcmp(d.state, "LOCKED") == 0);
    expect("parcel", d.parcel == 1 && d.lock == 1 && d.door == 0);
    expect("formats", proto_format_data(frame, sizeof(frame), &d) > 0);

    command(&p, "test", 1);
    command(&p, "latch", 0);
    parcel_snapshot(&p, &d);
    expect("test snapshot formats", proto_format_data(frame, sizeof(frame), &d) > 0);
    expect("lock follows the test latch", d.lock == 0);
}

int main(void)
{
    test_boot_calibrates_and_arms();
    test_boot_with_door_open_is_not_a_break_in();
    test_delivery_through_the_slot_is_not_tamper();
    test_parcel_detection_has_hysteresis();
    test_missing_readings_change_nothing();
    test_forced_door_raises_the_alarm();
    test_alarm_outlasts_a_shut_door();
    test_silence_then_rearm();
    test_local_button_silences_once();
    test_unlock_collect_and_relock();
    test_lamp_lights_while_door_open();
    test_unlock_window_expires();
    test_lock_command();
    test_unlock_during_alarm();
    test_light_threshold_command();
    test_recalibrate_command();
    test_hot_with_hysteresis();
    test_test_mode_drives_each_output();
    test_test_mode_pauses_the_logic();
    test_outputs_ignored_outside_test_mode();
    test_leaving_test_mode_rearms();
    test_test_mode_times_out();
    test_every_event_name_fits_an_event_frame();
    test_snapshot_fits_a_frame();

    printf("\n%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
