/* Copyright (c) 2003-2006 Marcus Geelnard
 *
 * This software is provided 'as-is', without any express or implied
 * warranty. In no event will the authors be held liable for any damages
 * arising from the use of this software.
 *
 * Permission is granted to anyone to use this software for any purpose,
 * including commercial applications, and to alter it and redistribute it
 * freely, subject to the following restrictions:
 *
 * 1. The origin of this software must not be misrepresented; you must not claim
 *    that you wrote the original software. If you use this software in a
 *    product, an acknowledgment in the product documentation would be
 *    appreciated but is not required.
 *
 * 2. Altered source versions must be plainly marked as such, and must not be
 *    misrepresented as being the original software.
 *
 * 3. This notice may not be removed or altered from any source distribution. */

/* Altered for saturn-fullset (Sebastian Toyos, 21-12-2026, #942): the loop moves pointers, not indexes, and a match is
 * copied by match_copy.h, by longwords where it can be; it copied one byte at a time from two sums each. The output is
 * the same. */

#include <stdint.h>

#include "match_copy.h"

/* Read uint32_teger with variable number of bytes depending on value */
static int _var_size_read(uint32_t *x, uint8_t *buffer);

void
bcl_lz_decompress(uint8_t *in, uint8_t *out, uint32_t in_size)
{
    const uint8_t * const in_end = in + in_size;
    uint32_t marker, symbol, length, offset;

    /* Do we have anything to uncompress? */
    if (in_size < 1) {
        return;
    }

    /* Get marker symbol from input stream */
    marker = *in++;

    /* Main decompression loop */
    do {
        symbol = *in++;

        if (symbol == marker) {
            /* We had a marker byte */
            if (*in == 0) {
                /* It was a single occurrence of the marker byte */
                *out++ = (uint8_t)marker;
                ++in;
            } else {
                /* Extract true length and offset */
                in += _var_size_read(&length, in);
                in += _var_size_read(&offset, in);

                /* Copy corresponding data from history window */
                if (length >= MATCH_LONG_MIN) {
                    out = match_long_copy(out, offset, length);
                } else if (length != 0) {
                    out = match_bytes_copy(out, out - offset, length);
                }
            }
        } else {
            /* No marker, plain copy */
            *out++ = (uint8_t)symbol;
        }
    } while (in < in_end);
}

static int
_var_size_read(uint32_t *x, uint8_t *buffer)
{
    uint32_t y;
    y = 0;

    /* Read complete value (stop when byte contains zero in 8:th bit) */
    uint32_t num_bytes;
    num_bytes = 0;

    uint32_t b;

    do {
        b = (uint32_t)(*buffer++);
        y = (y << 7) | (b & 0x0000007F);

        ++num_bytes;
    } while ((b & 0x00000080) != 0x00000000);

    /* Store value in x */
    *x = y;

    /* Return number of bytes read */
    return num_bytes;
}
