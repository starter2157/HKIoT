/**
 * parcel.h — the parcel box's decisions: is there a parcel, is the door open,
 * is it locked, should it be sounding the alarm.
 *
 * Every decision the box makes happens here, on the STM32, which is why the
 * alarm still sounds with the network down. Like proto.c, this module has no
 * HAL or FreeRTOS includes, so tests/ compiles it on a laptop and drives it
 * through every scenario the demo shows.
 *
 * Inputs arrive once per tick as scaled integers: distance in tenths of a cm,
 * light as a percentage, temperature in tenths of a degree. Outputs are plain
 * flags that the caller turns into servo angles, GPIO levels and frames.
 */
#ifndef PARCEL_H
#define PARCEL_H

#include <stdbool.h>
#include <stdint.h>

#include "proto.h"

/** Update rate every time-based constant below assumes. */
#define PARCEL_HZ                20u
#define PARCEL_TICKS(ms)         ((uint32_t)(ms) * PARCEL_HZ / 1000u)

/* Door. Light must stay above the threshold this long to count as the door
   opening. A parcel pushed through the drop slot lets light in for well under
   a second; a door held open does not — that difference is the tamper test. */
#define PARCEL_DOOR_OPEN_MS      1500u
#define PARCEL_DOOR_CLOSE_MS     500u
#define PARCEL_DEFAULT_LDR_TH    50u     /* percent */

/* Parcel. The distance must fall this far below the empty-box reading, and
   stay there, before it counts; it must recover half that before it clears. */
#define PARCEL_MARGIN_CM10       30      /* 3 cm */
#define PARCEL_CONFIRM_MS        500u
#define PARCEL_CAL_SAMPLES       20u     /* empty-box readings averaged */

/* Lock. */
#define PARCEL_UNLOCK_WINDOW_MS  30000u  /* relock if nobody opens the door */
#define PARCEL_RELOCK_MS         3000u   /* door shut this long, then relock */

/* Temperature inside the box. */
#define PARCEL_HOT_C10           350     /* 35.0 C */
#define PARCEL_HOT_HYST_C10      10

/* Test mode ends by itself after this long without a test command, so a
   forgotten session cannot leave the box unlocked or buzzing. */
#define PARCEL_TEST_TIMEOUT_MS   120000u

#define PARCEL_EVENT_MAX         6u

typedef enum {
    PARCEL_LOCKED = 0,   /**< latch engaged, door shut                     */
    PARCEL_UNLOCKED,     /**< owner released the latch, door not yet open  */
    PARCEL_OPEN,         /**< door open with permission                    */
    PARCEL_ALARM         /**< door opened while locked                     */
} parcel_state_t;

typedef struct {
    int16_t dist_cm10;   /**< < 0 when there is no fresh reading this tick */
    uint8_t light;       /**< 0-100 %                                      */
    bool    have_temp;   /**< false until the first DHT11 reading          */
    int16_t temp_c10;
    int16_t humidity;
    bool    button;      /**< local silence button held this tick          */
} parcel_input_t;

typedef struct {
    bool latch_locked;
    bool flag_up;
    bool buzzer;
    bool beacon;         /**< the relay-switched alarm light */
    bool led;            /**< status LED: lit while locked   */
} parcel_output_t;

typedef struct {
    /* Settings, changed by command. */
    uint8_t  ldr_th;
    int16_t  empty_cm10;      /**< < 0 until the empty box has been measured */

    /* State. */
    parcel_state_t state;
    bool     parcel;
    bool     door_open;
    bool     hot;
    bool     silenced;
    bool     config_changed;  /**< caller should send a status frame, then clear */

    uint32_t now;             /**< ticks since parcel_init */
    uint32_t state_since;
    uint32_t door_since;      /**< tick the door last changed state */
    uint32_t door_count;
    uint32_t parcel_count;
    bool     cal_pending;
    int32_t  cal_sum;
    uint32_t cal_n;
    uint32_t chirp_start;
    bool     chirping;
    bool     button_was;

    /* Test mode: the automatic logic is paused and every output follows
       test_out, set one by one from the dashboard. */
    bool            test;
    parcel_output_t test_out;
    uint32_t        test_touched;   /**< tick of the last test command */

    parcel_input_t in;        /**< last inputs, for snapshots */
    int16_t  shown_dist;      /**< last fresh distance, for snapshots */
    uint32_t shown_dist_at;

    const char *events[PARCEL_EVENT_MAX];
    uint8_t     n_events;
} parcel_t;

/**
 * Start in OPEN, uncalibrated and empty. The box arms itself once it has seen
 * the door shut for PARCEL_RELOCK_MS, so powering up with the door open does
 * not raise a false tamper alarm; the first readings calibrate the empty box.
 */
void parcel_init(parcel_t *p);

/**
 * Act on a command from the dashboard. Fields it does not carry are ignored.
 *
 * test=1 pauses the automatic logic and hands each output to the dashboard;
 * latch/flag/buzz/led/lamp are honoured only then, and unlock/lock/silence are
 * ignored then. test=0, or PARCEL_TEST_TIMEOUT_MS without a test command,
 * returns to automatic in OPEN, so the box re-arms once the door is shut.
 */
void parcel_apply_cmd(parcel_t *p, const proto_cmd_t *cmd);

/** Advance one tick. Call at PARCEL_HZ. */
void parcel_update(parcel_t *p, const parcel_input_t *in, parcel_output_t *out);

/**
 * Pop the oldest pending event — "delivered", "tamper", "locked" and so on —
 * or NULL when there is none. The names are string literals.
 */
const char *parcel_next_event(parcel_t *p);

const char *parcel_state_name(parcel_state_t s);

/** Render the current state as a telemetry frame payload. */
void parcel_snapshot(const parcel_t *p, proto_data_t *out);

#endif /* PARCEL_H */
