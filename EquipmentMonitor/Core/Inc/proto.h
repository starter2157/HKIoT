/**
 * proto.h — STM32 <-> ESP32 serial frames.
 *
 * Implements docs/PROTOCOL.md v2.1 (parcel box):
 *
 *     #<type>,<key>=<value>,...*<checksum>\n
 *
 * This module is deliberately free of HAL and FreeRTOS includes so it can be
 * compiled and unit-tested on a host machine — see tests/.
 *
 * All values cross this boundary as scaled integers, never floats. Formatting a
 * float with newlib-nano's printf silently prints nothing unless the project is
 * linked with -u _printf_float, which is an easy trap to fall into; fixed-point
 * sidesteps it entirely.
 */
#ifndef PROTO_H
#define PROTO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/** Longest frame this protocol allows, excluding the terminating newline. */
#define PROTO_MAX_FRAME 120

typedef enum {
    PROTO_OK = 0,
    PROTO_ERR_FRAMING,   /**< no leading '#', no '*', or no terminator   */
    PROTO_ERR_CHECKSUM,  /**< checksum digits did not match the payload  */
    PROTO_ERR_TYPE,      /**< well-formed, but not the type asked for    */
    PROTO_ERR_TOO_LONG   /**< exceeded PROTO_MAX_FRAME                   */
} proto_result_t;

/** One telemetry sample, in the scaled units the wire format uses. */
typedef struct {
    const char *state;    /**< lock state name, e.g. "LOCKED"            */
    uint8_t parcel;       /**< 0 or 1                                    */
    int16_t dist_cm10;    /**< ultrasonic distance, tenths of a cm; <0 = no reading */
    uint8_t light;        /**< light inside the box, 0-100 %             */
    uint8_t door;         /**< 1 = door open                             */
    uint8_t lock;         /**< 1 = latch engaged                         */
    uint8_t alarm;        /**< 1 = tamper alarm raised                   */
    uint8_t mute;         /**< 1 = alarm raised but silenced             */
    uint8_t hot;          /**< 1 = inside temperature over the limit     */
    int16_t temp_c10;     /**< temperature, tenths of a degree C         */
    int16_t humidity;     /**< relative humidity, whole percent          */
} proto_data_t;

/** Slow-changing settings, sent at boot, periodically and after a change. */
typedef struct {
    const char *fw;
    uint32_t    uptime_s;
    uint8_t     ldr_th;      /**< door-open light threshold, %            */
    int16_t     empty_cm10;  /**< calibrated empty-box distance; <0 = not yet */

    /* Test mode. The output fields are only sent while test is true. */
    bool        test;
    uint8_t     latch, flag, buzz, led, lamp;   /**< each 0 or 1 */
} proto_status_t;

/**
 * A received command. Every field is optional, so each carries a `has_` flag —
 * the sender transmits only what it wants done.
 */
typedef struct {
    bool    has_unlock;   /**< unlock=1  — release the latch            */
    bool    has_lock;     /**< lock=1    — engage it now                */
    bool    has_silence;  /**< silence=1 — stop the alarm sounding      */
    bool    has_cal;      /**< cal=1     — re-measure the empty box     */
    bool    has_ldr_th;   /**< ldr_th=N  — door-open threshold, 0-100 % */
    uint8_t ldr_th;

    /* Test mode: drive each output by hand. Each takes 0 or 1. */
    bool    has_test;  bool test;    /**< test=1 enter, test=0 leave       */
    bool    has_latch; bool latch;   /**< latch servo, 1 = locked position */
    bool    has_flag;  bool flag;    /**< flag servo, 1 = raised           */
    bool    has_buzz;  bool buzz;    /**< buzzer                           */
    bool    has_led;   bool led;     /**< status LED                       */
    bool    has_lamp;  bool lamp;    /**< relay-switched USB lamp          */
} proto_cmd_t;

/**
 * XOR of every byte of @p payload — the characters between '#' and '*',
 * both exclusive. NMEA 0183 scheme.
 */
uint8_t proto_checksum(const char *payload, size_t len);

/**
 * Render a 'D' telemetry frame into @p out, newline included.
 * Returns the number of characters written, or -1 if @p cap was too small.
 */
int proto_format_data(char *out, size_t cap, const proto_data_t *d);

/**
 * Render an 'S' status frame into @p out, newline included.
 * Returns the number of characters written, or -1 if @p cap was too small.
 */
int proto_format_status(char *out, size_t cap, const proto_status_t *st);

/**
 * Render an 'E' event frame, "#E,ev=<name>*ck\n".
 * @p ev must be 1-24 characters of [a-z_]; anything else returns -1, so an
 * event name can never smuggle a ',' or '*' into the frame.
 */
int proto_format_event(char *out, size_t cap, const char *ev);

/**
 * Parse one 'C' command frame.
 *
 * @p frame points at a single frame; a trailing '\r' or '\n' is tolerated.
 * On PROTO_OK, @p out holds only the fields the frame actually carried.
 * Unknown keys are ignored rather than rejected, so one side can add a field
 * without breaking the other.
 */
proto_result_t proto_parse_cmd(const char *frame, proto_cmd_t *out);

#endif /* PROTO_H */
