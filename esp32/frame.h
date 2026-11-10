/**
 * frame.h — the serial framing from docs/PROTOCOL.md, ESP32 side.
 *
 * Deliberately generic: this verifies the envelope and hands back the raw
 * payload, but knows nothing about which keys exist. The bridge translates
 * key=value to JSON and back without a table of field names, so adding a field
 * to the protocol needs no change here at all.
 */
#pragma once

#include <Arduino.h>

/** Longest frame, excluding the terminating newline. Matches proto.h. */
static const size_t FRAME_MAX = 120;

/** XOR of every character between '#' and '*', both exclusive. */
uint8_t frameChecksum(const char *s, size_t len);

/**
 * Verify one received line.
 *
 * On success @p type holds the frame letter ('D', 'S', ...) and @p payload the
 * comma-separated fields that followed it, without the leading type or comma.
 * Returns false for anything malformed or with a bad checksum — the caller
 * drops it; the sender repeats itself within the second.
 */
bool frameVerify(const char *line, char *type, char *payload, size_t payloadCap);

/**
 * Build "#<type><payload>*<ck>\n" into @p out.
 * @p payload must start with its own leading comma, e.g. ",relay=1".
 * Returns the length written, or -1 if it would not fit.
 */
int frameBuild(char type, const char *payload, char *out, size_t cap);
