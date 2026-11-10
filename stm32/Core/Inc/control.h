/**
 * control.h — alarm state machine and relay policy.
 *
 * This is where the device decides things for itself. It runs on the STM32 and
 * not in the cloud so that the relay still behaves correctly when WiFi is down,
 * which during a demo is not a hypothetical.
 *
 * Like proto.c, this module avoids HAL and FreeRTOS so it can be unit-tested on
 * a host. Everything is fixed-point integer: the caller converts the sensor
 * drivers' floats at the boundary.
 */
#ifndef CONTROL_H
#define CONTROL_H

#include <stdbool.h>
#include <stdint.h>

#include "proto.h"

/** Update rate the time-based constants below assume. */
#define CONTROL_HZ              10u

/* Vibration, hundredths of g. Separate trip and clear levels stop a signal
   hovering at the threshold from chattering the alarm on and off. */
#define CONTROL_VIB_TRIP_CG     15
#define CONTROL_VIB_CLEAR_CG    8

/** Tilt away from level, tenths of a degree, on either axis. */
#define CONTROL_TILT_TRIP_D10   300

/** Consecutive updates a condition must hold before it counts. */
#define CONTROL_TRIP_SAMPLES    3

/** Once raised, the alarm stays up at least this long. */
#define CONTROL_MIN_ALARM_TICKS (5u * CONTROL_HZ)

/** Deadband around the setpoint, tenths of a degree. */
#define CONTROL_TEMP_HYST_C10   5

/** Setpoint used until the dashboard says otherwise. */
#define CONTROL_DEFAULT_SP_C10  280

typedef struct {
    int16_t temp_c10;
    int16_t humidity;
    int16_t pitch_d10;
    int16_t roll_d10;
    int16_t vib_cg;
} control_input_t;

typedef struct {
    /* Settings, changed by command. */
    proto_mode_t mode;
    int16_t      setpoint_c10;
    bool         commanded_relay;

    /* State. */
    bool         alarm;
    bool         relay;
    uint8_t      trip_count;
    uint8_t      clear_count;
    uint32_t     alarm_ticks;
} control_t;

/** Start in automatic mode with the relay off and no alarm. */
void control_init(control_t *c);

/** Merge in a command. Fields the command did not carry are left alone. */
void control_apply_cmd(control_t *c, const proto_cmd_t *cmd);

/** Advance one tick. Call at CONTROL_HZ. */
void control_update(control_t *c, const control_input_t *in);

/** Render the current input and state as a telemetry frame payload. */
void control_snapshot(const control_t *c, const control_input_t *in,
                      proto_data_t *out);

#endif /* CONTROL_H */
