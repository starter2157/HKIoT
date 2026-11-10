/**
 * frame.cpp — see frame.h.
 */
#include "frame.h"

#include <string.h>

static int unhex(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

uint8_t frameChecksum(const char *s, size_t len)
{
    uint8_t sum = 0;

    for (size_t i = 0; i < len; i++) {
        sum ^= (uint8_t)s[i];
    }
    return sum;
}

bool frameVerify(const char *line, char *type, char *payload, size_t payloadCap)
{
    char        work[FRAME_MAX + 1];
    const char *star;
    size_t      len;
    int         hi, lo;

    if (line == nullptr || line[0] != '#') {
        return false;
    }
    line++;

    len = strcspn(line, "\r\n");
    if (len > FRAME_MAX || len < 4) {      /* at least "X*00" */
        return false;
    }
    memcpy(work, line, len);
    work[len] = '\0';

    star = strrchr(work, '*');
    if (star == nullptr || star[1] == '\0' || star[2] == '\0') {
        return false;
    }

    hi = unhex(star[1]);
    lo = unhex(star[2]);
    if (hi < 0 || lo < 0) {
        return false;
    }

    size_t payloadLen = (size_t)(star - work);
    if (frameChecksum(work, payloadLen) != (uint8_t)((hi << 4) | lo)) {
        return false;
    }

    *type = work[0];

    /* Everything after the type letter, including its leading comma. */
    size_t restLen = payloadLen - 1;
    if (restLen + 1 > payloadCap) {
        return false;
    }
    memcpy(payload, work + 1, restLen);
    payload[restLen] = '\0';

    return true;
}

int frameBuild(char type, const char *payload, char *out, size_t cap)
{
    char    body[FRAME_MAX + 1];
    int     n;
    uint8_t ck;

    n = snprintf(body, sizeof(body), "%c%s", type, payload);
    if (n < 0 || (size_t)n >= sizeof(body)) {
        return -1;
    }

    ck = frameChecksum(body, (size_t)n);

    n = snprintf(out, cap, "#%s*%02X\n", body, ck);
    if (n < 0 || (size_t)n >= cap) {
        return -1;
    }
    return n;
}
