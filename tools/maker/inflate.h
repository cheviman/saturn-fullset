/**
 *    Name:         inflate.h
 *    Description:  DEFLATE (RFC 1951) decompression, for a .zip of the player's (#1099).
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Author:       Sebastian Toyos
 *
 *    From OutRunners' runtime/src/inflate.h, whose author gives it here under this repository's MIT licence.
 */
#ifndef MAKER_INFLATE_H
#define MAKER_INFLATE_H

#include <stddef.h>
#include <stdint.h>

/* The raw DEFLATE stream 'in' into 'out', which takes exactly 'out_size' bytes: 1 when it does */
int inflate_raw(const uint8_t *in, size_t in_size, uint8_t *out, size_t out_size);

#endif
