/*-
 * Copyright (c) 2019 Christophe Meessen
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE. */

/*-
 * Computing the square root of an integer or a fixed point integer into a fixed
 * point integer. A fixed point is a 32 bit value with the comma between the
 * bits 15 and 16, where bit 0 is the less significant bit of the value.
 *
 * The algorithm uses the property that computing x² is trivial compared to the
 * sqrt. It will thus search the biggest x so that x² <= v, assuming we compute
 * sqrt(v).
 *
 * The algorithm tests each bit of x starting with the most significant toward
 * the less significant. It tests if the bit must be set or not.
 *
 * The algorithm uses the relation (x + a)² = x² + 2ax + a² to add the bit
 * efficiently. Instead of computing x² it keeps track of (x + a)² - x².
 *
 * When computing sqrt(v), r = v - x², q = 2ax, b = a² and t = 2ax + a2.
 *
 * Note that the input integers are signed and that the sign bit is used in the
 * computation. To accept unsigned integer as input, unfolding the initial loop
 * is required to handle this particular case. See the usenet discussion for the
 * proposed solution.
 *
 * Algorithm and code Author Christophe Meessen 1993. */

#include <gamemath/fix16.h>

/* #301: libyaul's loop lost the remainder's top bit. It ran its 24 steps with b from 2^30 down to 2^7, one for each
 * bit of the root (the root of a fix16 is the integer root of its raw value << 16, 24 bits: 181.02 is 0xB504F3),
 * and shifted the remainder r left at the end of each step. After a step r is under q + 2b, the gap to the next
 * candidate's square ((x + a)^2 - x^2 in the loop's scale), up to 2^32 since q's bits are 2b's for b from 2^30 to
 * 2^7; shifted, it needs 33 bits, and the shift dropped the 33rd. From a value of 2^30 raw (16384.0, a root of 128)
 * on, the remainder it compared was then 2^32 short and the root came out short: 0x40000200 by one step, 30000.0
 * gave 160.15 for 173.21, 0x7FFFFFFF was 227 steps short, and 855,580,710 of the 2^31 values from 0 to 0x7FFFFFFF
 * were wrong (this file's loop and libyaul's, compiled for the PC and run on every 32-bit value against the integer
 * root, 29-11-2026: this one is exact on all of them; fix16_vec3.py had measured 160.15 for a length of 173.2,
 * #136).
 *
 * The first step is unrolled, as Meessen's note above says: it runs at the value's scale, with nothing shifted
 * before it, and the loop runs the other 23 steps with q and b at half libyaul's values, comparing r with t before
 * r's shift where libyaul compared after it: libyaul tested 2r >= 2t, this tests r >= t, the same test since
 * libyaul's t was even (its b was 2^7 or more and its q's bits were 2b's). r is then the remainder at half scale:
 * after a step it is under q + 2b, which is at most 2^31 since q's bits are 2b's for b from 2^29 (the first step's,
 * halved) down to the step's, so r's shift keeps every bit. The first step could not run at half scale: it would
 * halve the value and lose its lowest bit. The loop is the same code as libyaul's, one step shorter. The root is the
 * floor of the exact one for every 32-bit value read as unsigned: every fix16 from 0 to 0x7FFFFFFF, and a negative
 * fix16 as its value plus 65536.0 (fix16.h; sdk/tests/fix16_sqrt.py checks both against the integer root). */

/* The first step's bit: b = t = 2^30 (q is 0). After it, q at the loop's half scale is (t + b) / 2, also 2^30. */
#define SQRT_FIRST_BIT                  0x40000000UL
#define SQRT_FIRST_Q                    0x40000000UL
/* The loop's b, at half scale: the second step's 2^29 halved down to the last one's 2^7 halved. */
#define SQRT_LOOP_FIRST_BIT             0x10000000UL
#define SQRT_LOOP_LAST_BIT              0x00000040UL
/* q ends as the root times 2^8 at libyaul's scale, 2^7 at half scale. */
#define SQRT_RESULT_SHIFT               7

//ok, 29-11-2026
fix16_t
fix16_sqrt(fix16_t value)
{
    uint32_t t;

    uint32_t r;
    r = value;

    uint32_t q;
    q = 0;

    if (r >= SQRT_FIRST_BIT) {
        r -= SQRT_FIRST_BIT;
        q = SQRT_FIRST_Q;
    }

    uint32_t b;
    b = SQRT_LOOP_FIRST_BIT;

    while (b >= SQRT_LOOP_LAST_BIT) {
        t = q + b;

        if (r >= t) {
            r -= t;
            q = t + b; /* Equivalent to q += 2 * b */
        }

        r <<= 1;
        b >>= 1;
    }

    q >>= SQRT_RESULT_SHIFT;

    return q;
}
