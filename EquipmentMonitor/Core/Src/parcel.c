/**
 * parcel.c — see parcel.h.
 */
#include "parcel.h"

#include <string.h>

static void push_event(parcel_t *p, const char *ev)
{
    if (p->n_events < PARCEL_EVENT_MAX) {
        p->events[p->n_events++] = ev;
    }
}

static void enter(parcel_t *p, parcel_state_t s)
{
    p->state = s;
    p->state_since = p->now;
}

static uint32_t since(const parcel_t *p, uint32_t tick)
{
    return p->now - tick;
}

/** True during the first half of every 2 × @p half_ms period. */
static bool blink(const parcel_t *p, uint32_t half_ms)
{
    uint32_t half = PARCEL_TICKS(half_ms);

    if (half == 0) {
        half = 1;
    }
    return ((p->now / half) % 2u) == 0u;
}

void parcel_init(parcel_t *p)
{
    memset(p, 0, sizeof(*p));
    p->ldr_th      = PARCEL_DEFAULT_LDR_TH;
    p->empty_cm10  = -1;
    p->state       = PARCEL_OPEN;
    p->cal_pending = true;
    p->shown_dist  = -1;
}

static void test_begin(parcel_t *p)
{
    memset(&p->test_out, 0, sizeof(p->test_out));
    /* The latch stays where it is, so entering test mode never opens a box
       on its own; everything else starts off. */
    p->test_out.latch_locked = p->state == PARCEL_LOCKED || p->state == PARCEL_ALARM;
    p->test = true;
    p->test_touched = p->now;
    p->silenced = false;
    p->chirping = false;
    p->config_changed = true;
    push_event(p, "test_start");
}

static void test_end(parcel_t *p)
{
    p->test = false;
    p->parcel_count = 0;
    p->door_count = 0;
    p->door_since = p->now;
    /* OPEN re-arms after the door has been shut PARCEL_RELOCK_MS, the same
       way the box arms at boot — so ending a test with the lid up is not a
       break-in. */
    enter(p, PARCEL_OPEN);
    p->config_changed = true;
    push_event(p, "test_end");
}

/** Apply the test-mode part of a command. Returns true while in test mode. */
static bool apply_test_cmd(parcel_t *p, const proto_cmd_t *cmd)
{
    if (cmd->has_test) {
        if (cmd->test && !p->test) {
            test_begin(p);
        } else if (!cmd->test && p->test) {
            test_end(p);
        }
    }
    if (!p->test) {
        return false;
    }

    if (cmd->has_latch) p->test_out.latch_locked = cmd->latch;
    if (cmd->has_flag)  p->test_out.flag_up      = cmd->flag;
    if (cmd->has_buzz)  p->test_out.buzzer       = cmd->buzz;
    if (cmd->has_led)   p->test_out.led          = cmd->led;
    if (cmd->has_lamp)  p->test_out.beacon       = cmd->lamp;

    if (cmd->has_test || cmd->has_latch || cmd->has_flag || cmd->has_buzz
        || cmd->has_led || cmd->has_lamp) {
        p->test_touched = p->now;
        p->config_changed = true;   /* report the outputs back at once */
    }
    return true;
}

void parcel_apply_cmd(parcel_t *p, const proto_cmd_t *cmd)
{
    bool testing = apply_test_cmd(p, cmd);

    if (testing) {
        /* The lock commands belong to the automatic logic, which is paused. */
    } else if (cmd->has_unlock) {
        if (p->state == PARCEL_LOCKED) {
            enter(p, PARCEL_UNLOCKED);
            push_event(p, "unlocked");
        } else if (p->state == PARCEL_ALARM) {
            /* The owner has seen the alarm and taken charge: stand it down.
               If the door is already open, go straight to OPEN so it relocks
               normally once shut. */
            p->silenced = false;
            enter(p, p->door_open ? PARCEL_OPEN : PARCEL_UNLOCKED);
            push_event(p, "unlocked");
        }
    }

    /* Only a released latch with the door shut can be locked; an open door
       relocks by itself once it closes. */
    if (!testing && cmd->has_lock && p->state == PARCEL_UNLOCKED) {
        enter(p, PARCEL_LOCKED);
        push_event(p, "locked");
    }

    if (!testing && cmd->has_silence && p->state == PARCEL_ALARM && !p->silenced) {
        p->silenced = true;
        push_event(p, "silenced");
    }

    if (cmd->has_ldr_th && cmd->ldr_th != p->ldr_th) {
        p->ldr_th = cmd->ldr_th;
        p->config_changed = true;
    }

    if (cmd->has_cal) {
        p->cal_pending = true;
        p->cal_sum = 0;
        p->cal_n = 0;
    }
}

/** Debounced door state: brightness must persist before it counts. */
static void update_door(parcel_t *p, uint8_t light)
{
    bool bright = light > p->ldr_th;

    if (bright == p->door_open) {
        p->door_count = 0;
        return;
    }

    p->door_count++;
    if (p->door_count >= PARCEL_TICKS(bright ? PARCEL_DOOR_OPEN_MS
                                             : PARCEL_DOOR_CLOSE_MS)) {
        p->door_open = bright;
        p->door_count = 0;
        p->door_since = p->now;
    }
}

/** Calibration, then parcel present/absent with hysteresis and a hold time. */
static void update_parcel(parcel_t *p, int16_t dist, bool bright)
{
    bool want;

    if (dist < 0) {
        return;                         /* no fresh reading this tick */
    }

    /* While light is getting in — the door opening, or a parcel coming
       through the slot — a hand or a falling parcel can be in the beam.
       Judge only a dark, shut box. This has to use the raw light, not the
       debounced door: the door takes 1.5 s to count as open, and an owner
       can reach in well before that. */
    if (bright || p->door_open) {
        p->parcel_count = 0;
        return;
    }

    if (p->cal_pending) {
        p->cal_sum += dist;
        p->cal_n++;
        if (p->cal_n >= PARCEL_CAL_SAMPLES) {
            p->empty_cm10 = (int16_t)(p->cal_sum / (int32_t)p->cal_n);
            p->cal_pending = false;
            p->cal_sum = 0;
            p->cal_n = 0;
            p->parcel = false;
            p->parcel_count = 0;
            p->config_changed = true;
            push_event(p, "calibrated");
        }
        return;
    }

    /* A parcel appears when the distance falls a full margin below empty,
       and is only gone once it recovers to within half a margin — so a
       reading wobbling at the boundary cannot flap between the two. */
    if (p->parcel) {
        want = dist <= p->empty_cm10 - PARCEL_MARGIN_CM10 / 2;
    } else {
        want = dist < p->empty_cm10 - PARCEL_MARGIN_CM10;
    }

    if (want == p->parcel) {
        p->parcel_count = 0;
        return;
    }
    if (++p->parcel_count < PARCEL_TICKS(PARCEL_CONFIRM_MS)) {
        return;
    }

    p->parcel_count = 0;
    p->parcel = want;
    if (want) {
        push_event(p, "delivered");
        p->chirping = true;
        p->chirp_start = p->now;
    } else {
        push_event(p, "picked_up");
    }
}

static void update_lock(parcel_t *p)
{
    switch (p->state) {
    case PARCEL_LOCKED:
        if (p->door_open) {
            p->silenced = false;
            enter(p, PARCEL_ALARM);
            push_event(p, "tamper");
        }
        break;

    case PARCEL_UNLOCKED:
        if (p->door_open) {
            enter(p, PARCEL_OPEN);
            push_event(p, "opened");
        } else if (since(p, p->state_since) >= PARCEL_TICKS(PARCEL_UNLOCK_WINDOW_MS)) {
            enter(p, PARCEL_LOCKED);
            push_event(p, "locked");
        }
        break;

    case PARCEL_OPEN:
        if (!p->door_open && since(p, p->door_since) >= PARCEL_TICKS(PARCEL_RELOCK_MS)) {
            enter(p, PARCEL_LOCKED);
            push_event(p, "locked");
        }
        break;

    case PARCEL_ALARM:
        /* An alarm nobody has acknowledged keeps sounding even if the door
           is pushed shut again. Once silenced, a shut door re-arms the box. */
        if (p->silenced && !p->door_open
            && since(p, p->door_since) >= PARCEL_TICKS(PARCEL_RELOCK_MS)) {
            p->silenced = false;
            enter(p, PARCEL_LOCKED);
            push_event(p, "locked");
        }
        break;
    }
}

static void update_button(parcel_t *p, bool pressed)
{
    /* Edge-triggered, so holding the button does nothing extra. This is the
       one way to quiet the box with the network down. */
    if (pressed && !p->button_was && p->state == PARCEL_ALARM && !p->silenced) {
        p->silenced = true;
        push_event(p, "silenced");
    }
    p->button_was = pressed;
}

static void update_hot(parcel_t *p, const parcel_input_t *in)
{
    if (!in->have_temp) {
        return;
    }
    if (!p->hot && in->temp_c10 > PARCEL_HOT_C10) {
        p->hot = true;
        push_event(p, "hot");
    } else if (p->hot && in->temp_c10 < PARCEL_HOT_C10 - PARCEL_HOT_HYST_C10) {
        p->hot = false;
    }
}

/** Two short beeps for a delivery: 100 ms on, 100 off, 100 on. */
static bool chirp_active(parcel_t *p)
{
    uint32_t beep = PARCEL_TICKS(100);
    uint32_t t;

    if (!p->chirping) {
        return false;
    }
    t = since(p, p->chirp_start);
    if (t >= 3u * beep) {
        p->chirping = false;
        return false;
    }
    return t < beep || t >= 2u * beep;
}

void parcel_update(parcel_t *p, const parcel_input_t *in, parcel_output_t *out)
{
    bool sounding;

    p->now++;
    p->in = *in;
    if (in->dist_cm10 >= 0) {
        p->shown_dist = in->dist_cm10;
        p->shown_dist_at = p->now;
    }

    update_door(p, in->light);

    if (p->test) {
        /* Sensors keep reporting; nothing is decided from them. */
        update_hot(p, in);
        p->button_was = in->button;
        if (since(p, p->test_touched) >= PARCEL_TICKS(PARCEL_TEST_TIMEOUT_MS)) {
            test_end(p);
        } else {
            *out = p->test_out;
            return;
        }
    }

    update_parcel(p, in->dist_cm10, in->light > p->ldr_th);
    update_lock(p);
    update_button(p, in->button);
    update_hot(p, in);

    sounding = p->state == PARCEL_ALARM && !p->silenced;

    out->latch_locked = p->state == PARCEL_LOCKED || p->state == PARCEL_ALARM;
    out->flag_up      = p->parcel;
    out->buzzer       = sounding ? blink(p, 250) : chirp_active(p);
    /* The relay lamp flashes during an alarm and otherwise lights the open box.
     * Mount it where the LDR cannot see it, or the door never reads as shut. */
    out->beacon       = sounding ? blink(p, 500) : p->door_open;

    if (p->state == PARCEL_ALARM) {
        out->led = blink(p, 125);
    } else {
        out->led = p->state == PARCEL_LOCKED;
    }
}

const char *parcel_next_event(parcel_t *p)
{
    const char *ev;

    if (p->n_events == 0) {
        return NULL;
    }
    ev = p->events[0];
    memmove(&p->events[0], &p->events[1],
            (size_t)(p->n_events - 1u) * sizeof(p->events[0]));
    p->n_events--;
    return ev;
}

const char *parcel_state_name(parcel_state_t s)
{
    switch (s) {
    case PARCEL_LOCKED:   return "LOCKED";
    case PARCEL_UNLOCKED: return "UNLOCKED";
    case PARCEL_OPEN:     return "OPEN";
    case PARCEL_ALARM:    return "ALARM";
    }
    return "?";
}

void parcel_snapshot(const parcel_t *p, proto_data_t *out)
{
    bool fresh = p->shown_dist >= 0
              && since(p, p->shown_dist_at) <= PARCEL_TICKS(1000);

    out->state     = p->test ? "TEST" : parcel_state_name(p->state);
    out->parcel    = p->parcel ? 1u : 0u;
    out->dist_cm10 = fresh ? p->shown_dist : -10;   /* renders as -1.0 */
    out->light     = p->in.light;
    out->door      = p->door_open ? 1u : 0u;
    if (p->test) {
        out->lock  = p->test_out.latch_locked ? 1u : 0u;
        out->alarm = 0u;
        out->mute  = 0u;
    } else {
        out->lock  = (p->state == PARCEL_LOCKED || p->state == PARCEL_ALARM) ? 1u : 0u;
        out->alarm = p->state == PARCEL_ALARM ? 1u : 0u;
        out->mute  = (p->state == PARCEL_ALARM && p->silenced) ? 1u : 0u;
    }
    out->hot       = p->hot ? 1u : 0u;
    out->temp_c10  = p->in.have_temp ? p->in.temp_c10 : 0;
    out->humidity  = p->in.have_temp ? p->in.humidity : 0;
}
