/* Archive of the original code from fuzziqer. No license was provided with the
 * released files, although fuzziqer stated using the source freely was fine as
 * long as he's credited for the compression and decompression code. */

/* Altered for saturn-fullset (#34), from sdk/janus/tools/bcl/prs.c, which make built as a program of its own:
 * its main and the file helpers it read (shared.c) are gone, and the compressor is bcl_prs_compress, declared in
 * bcl_encode.h, so satpack (tools/pack/satpack.c) calls it on the three platforms. The match search checks its
 * bounds before it compares: the original's first compare of 3 bytes ran with no bound, so in the last two bytes it
 * read past the input, and when what lay there matched, it wrote a copy past the file's end, which the decoder then
 * wrote past the output (satpack's guard caught it on a 4096-byte sprite16, 29-11-2026), and the stream hung on the
 * memory after the input, not the same on every platform. With the bounds first, a compare that stays inside the
 * input gives what it gave before. */

#include <inttypes.h>
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>



typedef struct {
    uint8_t bit_pos;
    uint8_t *control_byte_ptr;
    uint8_t *src_ptr_orig;
    uint8_t *dst_ptr_orig;
    uint8_t *src_ptr;
    uint8_t *dst_ptr;
} prs_compressor_t;



static void
_prs_put_control_bit(prs_compressor_t *pc, uint8_t bit)
{
    *pc->control_byte_ptr = *pc->control_byte_ptr >> 1;
    *pc->control_byte_ptr |= ((!!bit) << 7);
    pc->bit_pos++;

    if (pc->bit_pos >= 8) {
        pc->bit_pos = 0;
        pc->control_byte_ptr = pc->dst_ptr;
        pc->dst_ptr++;
    }
}

static void
_prs_put_control_bit_nosave(prs_compressor_t *pc, uint8_t bit)
{
    *pc->control_byte_ptr = *pc->control_byte_ptr >> 1;
    *pc->control_byte_ptr |= ((!!bit) << 7);
    pc->bit_pos++;
}

static void
_prs_put_control_save(prs_compressor_t *pc)
{
    if (pc->bit_pos >= 8) {
        pc->bit_pos = 0;
        pc->control_byte_ptr = pc->dst_ptr;
        pc->dst_ptr++;
    }
}

static void
_prs_put_static_data(prs_compressor_t *pc, uint8_t data)
{
    *pc->dst_ptr = data;
    pc->dst_ptr++;
}

static uint8_t
_prs_get_static_data(prs_compressor_t *pc)
{
    uint8_t data = *pc->src_ptr;
    pc->src_ptr++;
    return data;
}

static void
_prs_init(prs_compressor_t *pc, void *src, void *dst)
{
    pc->bit_pos = 0;
    pc->src_ptr = (uint8_t *)src;
    pc->src_ptr_orig = (uint8_t *)src;
    pc->dst_ptr = (uint8_t *)dst;
    pc->dst_ptr_orig = (uint8_t *)dst;
    pc->control_byte_ptr = pc->dst_ptr;
    pc->dst_ptr++;
}

static void
_prs_finish(prs_compressor_t *pc)
{
    _prs_put_control_bit(pc, 0);
    _prs_put_control_bit(pc, 1);

    if (pc->bit_pos != 0) {
        *pc->control_byte_ptr = ((*pc->control_byte_ptr << pc->bit_pos) >> 8);
    }

    _prs_put_static_data(pc, 0);
    _prs_put_static_data(pc, 0);
}

static void
_prs_rawbyte(prs_compressor_t *pc)
{
    _prs_put_control_bit_nosave(pc, 1);
    _prs_put_static_data(pc, _prs_get_static_data(pc));
    _prs_put_control_save(pc);
}

static void
_prs_shortcopy(prs_compressor_t *pc, int offset, uint8_t size)
{
    size -= 2;
    _prs_put_control_bit(pc, 0);
    _prs_put_control_bit(pc, 0);
    _prs_put_control_bit(pc, (size >> 1) & 1);
    _prs_put_control_bit_nosave(pc, size & 1);
    _prs_put_static_data(pc, offset & 0xFF);
    _prs_put_control_save(pc);
}

static void
_prs_longcopy(prs_compressor_t *pc, int offset, uint8_t size)
{
    uint8_t byte1, byte2;

    if (size <= 9) {
        _prs_put_control_bit(pc, 0);
        _prs_put_control_bit_nosave(pc, 1);
        _prs_put_static_data(pc, ((offset << 3) & 0xF8) | ((size - 2) & 0x07));
        _prs_put_static_data(pc, (offset >> 5) & 0xFF);
        _prs_put_control_save(pc);
    } else {
        _prs_put_control_bit(pc, 0);
        _prs_put_control_bit_nosave(pc, 1);
        _prs_put_static_data(pc, (offset << 3) & 0xF8);
        _prs_put_static_data(pc, (offset >> 5) & 0xFF);
        _prs_put_static_data(pc, size - 1);
        _prs_put_control_save(pc);
    }
}

static void
_prs_copy(prs_compressor_t *pc, int offset, uint8_t size)
{
    if ((offset > -0x100) && (size <= 5)) {
        _prs_shortcopy(pc, offset, size);
    } else {
        _prs_longcopy(pc, offset, size);
    }

    pc->src_ptr += size;
}

uint32_t
bcl_prs_compress(void *in, void *dest, uint32_t size)
{
    prs_compressor_t pc;
    int x, y, z;
    uint32_t xsize;
    int lsoffset, lssize;

    _prs_init(&pc, in, dest);

    for (x = 0; x < size; x++) {
        lsoffset = lssize = xsize = 0;

        for (y = x - 3; (y > 0) && (y > (x - 0x1FF0)) && (xsize < 255); y--) {
            xsize = 3;

            /* The bounds come before the compare: the original compared first, so near the end it read past the
             * input, and a match there ran past it (#34, below). */
            if (((x + xsize) <= size) && !memcmp((void *)((uintptr_t)in + y), (void *)((uintptr_t)in + x), xsize)) {
                do {
                    xsize++;
                } while ((xsize < 256) &&
                  ((y + xsize) < x) &&
                  ((x + xsize) <= size) &&
                  !memcmp((void *)((uintptr_t)in + y),
                    (void *)((uintptr_t)in + x),
                    xsize)
                    );

                xsize--;

                if (xsize > lssize) {
                    lsoffset = -(x - y);
                    lssize = xsize;
                }
            }
        }

        if (lssize == 0) {
            _prs_rawbyte(&pc);
        } else {
            _prs_copy(&pc, lsoffset, lssize);
            x += (lssize - 1);
        }
    }

    _prs_finish(&pc);

    return (pc.dst_ptr - pc.dst_ptr_orig);
}
