/*-
 * Copyright (c) Authors of libfixmath
 *
 * Permission is hereby granted, free of charge, to any person obtaining
 * a copy of this software and associated documentation files (the
 * "Software"), to deal in the Software without restriction, including
 * without limitation the rights to use, copy, modify, merge, publish,
 * distribute, sublicense, and/or sell copies of the Software, and to
 * permit persons to whom the Software is furnished to do so, subject to
 * the following conditions:
 *
 * The above copyright notice and this permission notice shall be
 * included in all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
 * EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
 * MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
 * NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE
 * LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION
 * OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION
 * WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 */

#include <stdint.h>

#include <gamemath/fix16.h>

/* The digits come from the highest down, each the whole part of a fraction of 2^32 times ten, which is one dmulu.l: MACH
 * the digit, MACL what is left (#927). libfixmath's took each by a division by a power of ten, and the rest and the
 * next power by two more, in software: 751 cycles a call with four decimals where this takes 190 (native emulator,
 * 21-12-2026). */
#define STR_BASE                10U
#define STR_WORD_SHIFT          32

/* The whole part, 32768 at most, over 10^4 as a fraction of 2^32, so its first digit is the whole part of that. The
 * factor is 2^32 / 10^4 rounded up, 0.27 over, which over the five digits adds at most 0.02 of the last one: a whole
 * number plus less than one has the whole number's digits. */
#define STR_WHOLE_DIGITS        5U
#define STR_WHOLE_FACTOR        429497U

/* 5 decimals is enough for full fix16_t precision: 6 and 7 give 5 too. */
#define STR_DECIMALS_MASK       7U
#define STR_DECIMALS_MAX        5U

#define STR_FRACTION_SHIFT      16

static inline char
_digit_next(uint32_t *fraction)
{
    const uint64_t product = (uint64_t)*fraction * STR_BASE;

    *fraction = (uint32_t)product;

    return (char)('0' + (uint32_t)(product >> STR_WORD_SHIFT));
}

size_t
fix16_str(fix16_t value, char *buffer, int32_t decimals)
{
    /* Negated as a word, so -32768.0's magnitude is 32768.0. */
    const uint32_t uvalue = (value >= 0) ? (uint32_t)value : (0U - (uint32_t)value);

    const char * const start_buffer = buffer;

    if (value < 0) {
        *buffer++ = '-';
    }

    /* The integer part, without its leading zeros but for a 0 alone. */
    const uint64_t whole = (uint64_t)(uvalue >> STR_FRACTION_SHIFT) * STR_WHOLE_FACTOR;

    uint32_t rest = (uint32_t)whole;
    char digit = (char)('0' + (uint32_t)(whole >> STR_WORD_SHIFT));
    uint32_t left = STR_WHOLE_DIGITS - 1;

    while ((digit == '0') && (left != 0)) {
        digit = _digit_next(&rest);
        left--;
    }

    *buffer++ = digit;

    while (left != 0) {
        *buffer++ = _digit_next(&rest);
        left--;
    }

    /* The decimals, if any: the fraction's own, cut and not rounded. */
    uint32_t count = (uint32_t)decimals & STR_DECIMALS_MASK;

    if (count != 0) {
        if (count > STR_DECIMALS_MAX) {
            count = STR_DECIMALS_MAX;
        }

        rest = uvalue << STR_FRACTION_SHIFT;
        *buffer++ = '.';

        do {
            *buffer++ = _digit_next(&rest);
            count--;
        } while (count != 0);
    }

    *buffer = '\0';

    return (buffer - start_buffer);
}
