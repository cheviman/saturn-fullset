/**
 *    Name:         bcl_lz4.c
 *    Description:  bcl_lz4_decompress: an LZ4 block (lz4_Block_format.md, no frame) into memory, with LZ4
 *                  1.10.0's own decoder (lz4/lz4.c, BSD-2-Clause), with its LZ4_memcpy for the SH-2 (lz4_copy.h).
 *    Version:      0.1.0
 *    Created:      29-11-2026
 *    Modified:     29-11-2026
 *    Author:       Sebastian Toyos
 *
 *    LZ4_decompress_safe and not _fast: it reads no byte past in_size and writes none past out_size, so a
 *    damaged file gives -1 instead of a write over the program (#34's flipped byte control).
 */

#include <stdint.h>

#include "bcl.h"

#include "lz4/lz4.h"

int32_t
bcl_lz4_decompress(const void *in, void *out, uint32_t in_size, uint32_t out_size)
{
	const int size = LZ4_decompress_safe(in, out, (int)in_size, (int)out_size);

	return (size < 0) ? -1 : (int32_t)size;
}
