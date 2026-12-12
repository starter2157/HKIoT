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
    int32_t     dw, df, tw, tf;
    const char *ds, *ts;
    int         n;

    split_fixed(d->dist_cm10, 10, &dw, &df, &ds);
    split_fixed(d->temp_c10,  10, &tw, &tf, &ts);

    n = snprintf(body, sizeof(body),
                 "D,st=%s,parcel=%u,dist=%s%ld.%ld,light=%u,door=%u,lock=%u,"
                 "alarm=%u,mute=%u,hot=%u,t=%s%ld.%ld,h=%d",
                 d->state ? d->state : "?",
                 (unsigned)(d->parcel ? 1u : 0u),
                 ds, (long)dw, (long)df,
                 (unsigned)d->light,
                 (unsigned)(d->door ? 1u : 0u),
                 (unsigned)(d->lock ? 1u : 0u),
                 (unsigned)(d->alarm ? 1u : 0u),
                 (unsigned)(d->mute ? 1u : 0u),
                 (unsigned)(d->hot ? 1u : 0u),
                 ts, (long)tw, (long)tf,
                 (int)d->humidity);

    if (n < 0 || (size_t)n >= sizeof(body)) {
        return -1;
    }
    return finish_frame(out, cap, body);
}

int proto_format_status(char *out, size_t cap, const proto_status_t *st)
{
    char        body[PROTO_MAX_FRAME];
    int32_t     ew, ef;
    const char *es;
    int         n;

    split_fixed(st->empty_cm10, 10, &ew, &ef, &es);

    n = snprintf(body, sizeof(body), "S,fw=%s,up=%lu,ldr_th=%u,empty=%s%ld.%ld",
                 st->fw, (unsigned long)st->uptime_s, (unsigned)st->ldr_th,
                 es, (long)ew, (long)ef);
    if (n < 0 || (size_t)n >= sizeof(body)) {
        return -1;
    }

    /* Only in test mode, so the everyday status frame stays as the spec shows. */
    if (st->test) {
        int m = snprintf(body + n, sizeof(body) - (size_t)n,
                         ",test=1,latch=%u,flag=%u,buzz=%u,led=%u,lamp=%u",
                         (unsigned)(st->latch ? 1u : 0u), (unsigned)(st->flag ? 1u : 0u),
                         (unsigned)(st->buzz ? 1u : 0u), (unsigned)(st->led ? 1u : 0u),
                         (unsigned)(st->lamp ? 1u : 0u));
        if (m < 0 || (size_t)(n + m) >= sizeof(body)) {
            return -1;
        }
    }
    return finish_frame(out, cap, body);
}

int proto_format_event(char *out, size_t cap, const char *ev)
{
    char   body[PROTO_MAX_FRAME];
    size_t len;

    if (ev == NULL) {
        return -1;
    }
    len = strlen(ev);
    if (len == 0 || len > 24) {
        return -1;
    }
    for (size_t i = 0; i < len; i++) {
        if (!((ev[i] >= 'a' && ev[i] <= 'z') || ev[i] == '_')) {
            return -1;
        }
    }

    snprintf(body, sizeof(body), "E,ev=%s", ev);
    return finish_frame(out, cap, body);
}

/** A flag command is only honoured as exactly "1"; anything else is dropped. */
static bool is_one(const char *value)
{
    int32_t v;
    return parse_fixed(value, 1, &v) && v == 1;
}

/**
 * A test-mode switch: exactly "0" or "1". Anything else leaves @p has false,
 * so a garbled value never moves a servo.
 */
static void parse_bit(const char *value, bool *has, bool *bit)
{
    int32_t v;

    if (parse_fixed(value, 1, &v) && (v == 0 || v == 1)) {
        *has = true;
        *bit = v == 1;
    }
}

/** Apply one key=value pair to @p out. Unknown keys are ignored by design. */
static void apply_field(const char *key, const char *value, proto_cmd_t *out)
{
    int32_t v;

    if (strcmp(key, "unlock") == 0) {
        out->has_unlock = is_one(value);
    } else if (strcmp(key, "lock") == 0) {
        out->has_lock = is_one(value);
    } else if (strcmp(key, "silence") == 0) {
        out->has_silence = is_one(value);
    } else if (strcmp(key, "cal") == 0) {
        out->has_cal = is_one(value);
    } else if (strcmp(key, "ldr_th") == 0) {
        if (parse_fixed(value, 1, &v) && v >= 0 && v <= 100) {
            out->has_ldr_th = true;
            out->ldr_th = (uint8_t)v;
        }
    } else if (strcmp(key, "test") == 0) {
        parse_bit(value, &out->has_test, &out->test);
    } else if (strcmp(key, "latch") == 0) {
        parse_bit(value, &out->has_latch, &out->latch);
    } else if (strcmp(key, "flag") == 0) {
        parse_bit(value, &out->has_flag, &out->flag);
    } else if (strcmp(key, "buzz") == 0) {
        parse_bit(value, &out->has_buzz, &out->buzz);
    } else if (strcmp(key, "led") == 0) {
        parse_bit(value, &out->has_led, &out->led);
    } else if (strcmp(key, "lamp") == 0) {
        parse_bit(value, &out->has_lamp, &out->lamp);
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
