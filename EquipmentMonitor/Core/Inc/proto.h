/**
 * proto.h — STM32 <-> ESP32 serial frames.
 *
 * Implements docs/PROTOCOL.md v1.0:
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
    PROTO_MODE_AUTO = 0,
    PROTO_MODE_MANUAL
} proto_mode_t;

typedef enum {
    PROTO_OK = 0,
    PROTO_ERR_FRAMING,   /**< no leading '#', no '*', or no terminator   */
    PROTO_ERR_CHECKSUM,  /**< checksum digits did not match the payload  */
    PROTO_ERR_TYPE,      /**< well-formed, but not the type asked for    */
    PROTO_ERR_TOO_LONG   /**< exceeded PROTO_MAX_FRAME                   */
} proto_result_t;

/** One telemetry sample, in the scaled units the wire format uses. */
typedef struct {
    int16_t temp_c10;     /**< temperature, tenths of a degree C   */
    int16_t humidity;     /**< relative humidity, whole percent    */
    int16_t pitch_d10;    /**< pitch, tenths of a degree           */
    int16_t roll_d10;     /**< roll, tenths of a degree            */
    int16_t vib_cg;       /**< vibration magnitude, hundredths of g */
    uint8_t alarm;        /**< 0 or 1                              */
    uint8_t relay;        /**< 0 or 1, as actually driven          */
} proto_data_t;

/**
 * A received command. Every field is optional, so each carries a `has_` flag —
 * the sender transmits only what changed.
 */
typedef struct {
    bool         has_relay;
    uint8_t      relay;
    bool         has_mode;
    proto_mode_t mode;
    bool         has_sp;
    int16_t      sp_c10;  /**< setpoint, tenths of a degree C */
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
int proto_format_status(char *out, size_t cap, const char *fw, uint32_t uptime_s);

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
