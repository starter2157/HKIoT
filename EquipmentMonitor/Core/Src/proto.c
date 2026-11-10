/**
 * proto.c — see proto.h and docs/PROTOCOL.md.
 */
#include "proto.h"

#include <stdio.h>
#include <string.h>

/* ---- helpers ----------------------------------------------------------- */

/** Two uppercase hex digits for a byte. */
static void hex2(uint8_t v, char *out)
{
    static const char digits[] = "0123456789ABCDEF";
    out[0] = digits[(v >> 4) & 0x0F];
    out[1] = digits[v & 0x0F];
}

/** Value of one hex digit, or -1 if it is not one. */
static int unhex(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

/**
 * Parse a decimal that may carry a fractional part, into a fixed-point integer
 * scaled by @p scale: with scale 10, "28.0" yields 280 and "-1.25" yields -12.
 *
 * Digits past the scale are truncated, not rounded. Returns false on a string
 * that is empty, carries no digits, or holds a character that does not belong.
 */
static bool parse_fixed(const char *s, int scale, int32_t *out)
{
    bool    negative = false;
    bool    seen_digit = false;
    int32_t whole = 0;
    int32_t frac = 0;
    int     frac_scale = scale;

    if (*s == '-') { negative = true; s++; }
    else if (*s == '+') { s++; }

    for (; *s >= '0' && *s <= '9'; s++) {
        whole = whole * 10 + (*s - '0');
        seen_digit = true;
    }

    if (*s == '.') {
        s++;
        for (; *s >= '0' && *s <= '9'; s++) {
            if (frac_scale > 1) {
                frac_scale /= 10;
                frac += (*s - '0') * frac_scale;
            }
            seen_digit = true;
        }
    }

    if (!seen_digit || *s != '\0') {
        return false;
    }

    *out = whole * scale + frac;
    if (negative) {
        *out = -*out;
    }
    return true;
}

/* ---- public ------------------------------------------------------------ */

uint8_t proto_checksum(const char *payload, size_t len)
{
    uint8_t sum = 0;

    for (size_t i = 0; i < len; i++) {
        sum ^= (uint8_t)payload[i];
    }
    return sum;
}

/**
 * Wrap an already-rendered payload as "#<payload>*<ck>\n".
 * @p body must hold the payload and nothing else.
 */
static int finish_frame(char *out, size_t cap, const char *body)
{
    size_t  body_len = strlen(body);
    uint8_t ck;

    /* '#' + body + '*' + 2 hex + '\n' + NUL */
    if (body_len + 6 > cap || body_len + 5 > PROTO_MAX_FRAME) {
        return -1;
    }

    ck = proto_checksum(body, body_len);

    out[0] = '#';
    memcpy(out + 1, body, body_len);
    out[body_len + 1] = '*';
    hex2(ck, out + body_len + 2);
    out[body_len + 4] = '\n';
    out[body_len + 5] = '\0';

    return (int)(body_len + 5);
}

/**
 * Split a signed fixed-point value into the parts "%d.%0*d" needs.
 * The sign always travels with the whole part, so -0.6 renders as "-0.6" and
 * not "0.-6": @p whole carries a '-' flag of its own when it would be zero.
 */
static void split_fixed(int32_t value, int scale, int32_t *whole, int32_t *frac,
                        const char **sign)
{
    *sign = (value < 0) ? "-" : "";
    if (value < 0) {
        value = -value;
    }
    *whole = value / scale;
    *frac  = value % scale;
}

int proto_format_data(char *out, size_t cap, const proto_data_t *d)
{
    char        body[PROTO_MAX_FRAME];
    int32_t     tw, tf, pw, pf, rw, rf, vw, vf;
    const char *ts, *ps, *rs, *vs;
    int         n;

    split_fixed(d->temp_c10,  10,  &tw, &tf, &ts);
    split_fixed(d->pitch_d10, 10,  &pw, &pf, &ps);
    split_fixed(d->roll_d10,  10,  &rw, &rf, &rs);
    split_fixed(d->vib_cg,    100, &vw, &vf, &vs);

    n = snprintf(body, sizeof(body),
                 "D,t=%s%ld.%ld,h=%d,pitch=%s%ld.%ld,roll=%s%ld.%ld,"
                 "vib=%s%ld.%02ld,alarm=%u,relay=%u",
                 ts, (long)tw, (long)tf,
                 (int)d->humidity,
                 ps, (long)pw, (long)pf,
                 rs, (long)rw, (long)rf,
                 vs, (long)vw, (long)vf,
                 (unsigned)(d->alarm ? 1u : 0u),
                 (unsigned)(d->relay ? 1u : 0u));

    if (n < 0 || (size_t)n >= sizeof(body)) {
        return -1;
    }
    return finish_frame(out, cap, body);
}

int proto_format_status(char *out, size_t cap, const char *fw, uint32_t uptime_s)
{
    char body[PROTO_MAX_FRAME];
    int  n;

    n = snprintf(body, sizeof(body), "S,fw=%s,up=%lu", fw, (unsigned long)uptime_s);
    if (n < 0 || (size_t)n >= sizeof(body)) {
        return -1;
    }
    return finish_frame(out, cap, body);
}

/** Apply one key=value pair to @p out. Unknown keys are ignored by design. */
static void apply_field(const char *key, const char *value, proto_cmd_t *out)
{
    int32_t v;

    if (strcmp(key, "relay") == 0) {
        if (parse_fixed(value, 1, &v) && (v == 0 || v == 1)) {
            out->has_relay = true;
            out->relay = (uint8_t)v;
        }
    } else if (strcmp(key, "mode") == 0) {
        if (strcmp(value, "auto") == 0) {
            out->has_mode = true;
            out->mode = PROTO_MODE_AUTO;
        } else if (strcmp(value, "manual") == 0) {
            out->has_mode = true;
            out->mode = PROTO_MODE_MANUAL;
        }
    } else if (strcmp(key, "sp") == 0) {
        if (parse_fixed(value, 10, &v) && v > -1000 && v < 1000) {
            out->has_sp = true;
            out->sp_c10 = (int16_t)v;
        }
    }
}

proto_result_t proto_parse_cmd(const char *frame, proto_cmd_t *out)
{
    char   work[PROTO_MAX_FRAME + 1];
    char  *star, *field, *save;
    size_t len;
    int    hi, lo;

    memset(out, 0, sizeof(*out));

    if (frame == NULL || frame[0] != '#') {
        return PROTO_ERR_FRAMING;
    }
    frame++;  /* past '#' */

    len = strcspn(frame, "\r\n");
    if (len > PROTO_MAX_FRAME) {
        return PROTO_ERR_TOO_LONG;
    }
    memcpy(work, frame, len);
    work[len] = '\0';

    star = strchr(work, '*');
    if (star == NULL || star[1] == '\0' || star[2] == '\0') {
        return PROTO_ERR_FRAMING;
    }

    hi = unhex(star[1]);
    lo = unhex(star[2]);
    if (hi < 0 || lo < 0) {
        return PROTO_ERR_FRAMING;
    }

    *star = '\0';  /* work now holds the payload alone */

    if (proto_checksum(work, strlen(work)) != (uint8_t)((hi << 4) | lo)) {
        return PROTO_ERR_CHECKSUM;
    }

    if (work[0] != 'C') {
        return PROTO_ERR_TYPE;
    }

    /* Skip the type and its comma; a bare "#C*xx" carries no fields. */
    field = strtok_r(work + 1, ",", &save);
    while (field != NULL) {
        char *eq = strchr(field, '=');

        if (eq != NULL) {
            *eq = '\0';
            apply_field(field, eq + 1, out);
        }
        field = strtok_r(NULL, ",", &save);
    }

    return PROTO_OK;
}
