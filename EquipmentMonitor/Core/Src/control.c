/**
 * control.c — see control.h.
 */
#include "control.h"

static int16_t abs16(int16_t v)
{
    return (v < 0) ? (int16_t)-v : v;
}

/** True while the raw signals look abnormal, before any debouncing. */
static bool is_abnormal(const control_input_t *in)
{
    return in->vib_cg > CONTROL_VIB_TRIP_CG
        || abs16(in->pitch_d10) > CONTROL_TILT_TRIP_D10
        || abs16(in->roll_d10)  > CONTROL_TILT_TRIP_D10;
}

/** True while everything has returned comfortably inside the limits. */
static bool is_settled(const control_input_t *in)
{
    return in->vib_cg < CONTROL_VIB_CLEAR_CG
        && abs16(in->pitch_d10) <= CONTROL_TILT_TRIP_D10
        && abs16(in->roll_d10)  <= CONTROL_TILT_TRIP_D10;
}

void control_init(control_t *c)
{
    c->mode            = PROTO_MODE_AUTO;
    c->setpoint_c10    = CONTROL_DEFAULT_SP_C10;
    c->commanded_relay = false;
    c->alarm           = false;
    c->relay           = false;
    c->trip_count      = 0;
    c->clear_count     = 0;
    c->alarm_ticks     = 0;
}

void control_apply_cmd(control_t *c, const proto_cmd_t *cmd)
{
    if (cmd->has_mode) {
        c->mode = cmd->mode;
    }
    if (cmd->has_sp) {
        c->setpoint_c10 = cmd->sp_c10;
    }
    if (cmd->has_relay) {
        c->commanded_relay = (cmd->relay != 0);
    }
}

/** Debounced alarm, with a minimum hold so a brief knock stays visible. */
static void update_alarm(control_t *c, const control_input_t *in)
{
    if (c->alarm_ticks < UINT32_MAX) {
        c->alarm_ticks++;
    }

    if (!c->alarm) {
        if (is_abnormal(in)) {
            if (c->trip_count < CONTROL_TRIP_SAMPLES) {
                c->trip_count++;
            }
            if (c->trip_count >= CONTROL_TRIP_SAMPLES) {
                c->alarm       = true;
                c->alarm_ticks = 0;
                c->clear_count = 0;
            }
        } else {
            c->trip_count = 0;
        }
        return;
    }

    /* Raised. Hold it for a while even if the disturbance has already passed —
       a one-second knock that clears instantly would be invisible on a
       dashboard that refreshes once a second. */
    if (c->alarm_ticks < CONTROL_MIN_ALARM_TICKS) {
        return;
    }

    if (is_settled(in)) {
        if (c->clear_count < CONTROL_TRIP_SAMPLES) {
            c->clear_count++;
        }
        if (c->clear_count >= CONTROL_TRIP_SAMPLES) {
            c->alarm      = false;
            c->trip_count = 0;
        }
    } else {
        c->clear_count = 0;
    }
}

/**
 * Relay policy.
 *
 * Manual mode does exactly what the dashboard asked, including during an alarm —
 * an operator who has taken control should not be overridden by the device.
 * Automatic mode holds the setpoint, and an alarm forces the output on so the
 * device still reacts with the network down.
 */
static void update_relay(control_t *c, const control_input_t *in)
{
    if (c->mode == PROTO_MODE_MANUAL) {
        c->relay = c->commanded_relay;
        return;
    }

    if (c->alarm) {
        c->relay = true;
        return;
    }

    if (in->temp_c10 > (int16_t)(c->setpoint_c10 + CONTROL_TEMP_HYST_C10)) {
        c->relay = true;
    } else if (in->temp_c10 < (int16_t)(c->setpoint_c10 - CONTROL_TEMP_HYST_C10)) {
        c->relay = false;
    }
    /* Inside the deadband the relay keeps its present state. */
}

void control_update(control_t *c, const control_input_t *in)
{
    update_alarm(c, in);
    update_relay(c, in);
}

void control_snapshot(const control_t *c, const control_input_t *in,
                      proto_data_t *out)
{
    out->temp_c10  = in->temp_c10;
    out->humidity  = in->humidity;
    out->pitch_d10 = in->pitch_d10;
    out->roll_d10  = in->roll_d10;
    out->vib_cg    = in->vib_cg;
    out->alarm     = c->alarm ? 1u : 0u;
    out->relay     = c->relay ? 1u : 0u;
}
