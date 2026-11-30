/* Archive of the original code from fuzziqer. No license was provided with the
 * released files, although fuzziqer stated using the source freely was fine as
 * long as he's credited for the compression and decompression code. */

/* Altered for saturn-fullset (#34): the copy's source was a uint32_t made from dst_ptr, which holds a pointer only
 * where pointers are 32 bits; it is a pointer now, dst_ptr plus the negative offset, the same sum on the SH-2, so
 * the host tool satpack can run this decoder too and check every stream it writes. */

#include <stdbool.h>
#include <stdint.h>

void
bcl_prs_decompress(void *in, void *out)
{
    uint32_t r3;         /* 6 unnamed registers */
    const uint8_t *r5;
    uint32_t bitpos = 9; /* 4 named registers */
    uint8_t *src_ptr = (uint8_t *)in;
    uint8_t *dst_ptr = (uint8_t *)out;
    uint8_t current_byte;
    bool flag;
    int offset;
    uint32_t x, t; /* 2 placed variables */

    current_byte = src_ptr[0];
    src_ptr++;

    while (true) {
        bitpos--;

        if (bitpos == 0) {
            current_byte = src_ptr[0];
            bitpos = 8;
            src_ptr++;
        }

        flag = current_byte & 1;
        current_byte = current_byte >> 1;

        if (flag) {
            dst_ptr[0] = src_ptr[0];
            src_ptr++;
            dst_ptr++;
            continue;
        }

        bitpos--;

        if (bitpos == 0) {
            current_byte = src_ptr[0];
            bitpos = 8;
            src_ptr++;
        }

        flag = current_byte & 1;
        current_byte = current_byte >> 1;

        if (flag) {
            r3 = src_ptr[0] & 0xFF;

            offset = ((src_ptr[1] & 0xFF) << 8) | r3;

            src_ptr += 2;

            if (offset == 0) {
                return;
            }

            r3 = r3 & 0x00000007;
            const int32_t back = (int32_t)(((uint32_t)offset >> 3) | 0xFFFFE000UL);

            if (r3 == 0) {
                flag = 0;
                r3 = src_ptr[0] & 0xFF;
                src_ptr++;
                r3++;
            } else {
                r3 += 2;
            }

            r5 = dst_ptr + back;
        } else {
            r3 = 0;

            for (x = 0; x < 2; x++) {
                bitpos--;

                if (bitpos == 0) {
                    current_byte = src_ptr[0];
                    bitpos = 8;
                    src_ptr++;
                }

                flag = current_byte & 1;
                current_byte = current_byte >> 1;
                offset = r3 << 1;
                r3 = offset | flag;
            }

            offset = (int32_t)(src_ptr[0] | 0xFFFFFF00UL);
            r3 += 2;
            src_ptr++;
            r5 = dst_ptr + offset;
        }

        if (r3 == 0) {
            continue;
        }

        t = r3;

        for (x = 0; x < t; x++) {
            dst_ptr[0] = *r5;
            r5++;
            r3++;
            dst_ptr++;
        }
    }
}
