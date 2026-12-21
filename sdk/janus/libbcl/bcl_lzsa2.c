/**
 *    Name:         bcl_lzsa2.c
 *    Description:  bcl_lzsa2_decompress: an LZSA2 stream (StreamFormat.md: a 3-byte header, then blocks behind a
 *                  3-byte frame each, a zero frame at the end) into memory, with LZSA 1.4.1's own block decoder
 *                  and frame reader (lzsa/, zlib), the block decoder with its copies altered for the SH-2 (#942); and
 *                  bcl_lzsa2_decompress_service, the same with a call every few kilobytes (#394).
 *    Version:      0.2.0
 *    Created:      29-11-2026
 *    Modified:     01-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The loop is lzsa_decompress_inmem's (LZSA 1.4.1, src/expand_inmem.c), for version 2 only: that file takes
 *    lib.h, which brings the compressor's headers, so the SH-2 build takes the three files the loop needs and
 *    not the rest. A compressed block is decoded with the previous block as its window, and an uncompressed one
 *    leaves the window as it was, as the reference does; the output's bound is the one change (below) (#34).
 */

#include <stdint.h>
#include <string.h>

#include "bcl.h"

#include "lzsa/expand_block_v2.h"
#include "lzsa/frame.h"

// Inlined in both callers: satpack builds this file with MSVC too (tools/CMakeLists.txt).
#ifdef _MSC_VER
#define BCL_INLINE __forceinline
#else
#define BCL_INLINE inline __attribute__((always_inline))
#endif

// StreamFormat.md: the header's third byte gives the version, and lzsa_decode_header answers 1 or 2.
#define LZSA2_FORMAT_VERSION 2

// The stream's loop, with a service (bcl_lzsa2_decompress_service()) or without one: inlined in each, so the one
// without is the loop it was before (#394).
static BCL_INLINE int32_t
_decompress(const void *in, void *out, uint32_t in_size, uint32_t out_size, bcl_service_t service, uint32_t step)
{
	const unsigned char *in_p = in;
	const unsigned char * const in_end = in_p + in_size;
	unsigned char *out_p = out;
	const unsigned char * const out_end = out_p + out_size;
	const int header_size = lzsa_get_header_size();
	const int frame_size = lzsa_get_frame_size();
	int previous_size = 0;
	int version = 0;

	if ((in_p + header_size) > in_end ||
	    lzsa_decode_header(in_p, header_size, &version) != 0 ||
	    version != LZSA2_FORMAT_VERSION) {
		return -1;
	}
	in_p += header_size;

	while (in_p < in_end) {
		unsigned int block_size = 0;
		int uncompressed = 0;

		if ((in_p + frame_size) > in_end ||
		    lzsa_decode_frame(in_p, frame_size, &block_size, &uncompressed) != 0) {
			return -1;
		}
		in_p += frame_size;

		// The zero frame ends the stream.
		if (block_size == 0) {
			break;
		}
		if ((in_p + block_size) > in_end) {
			return -1;
		}

		if (!uncompressed) {
			// The bound is what is left of out: the block decoder ends its output at pOutData +
			// nOutDataOffset + nBlockMaxSize, so lzsa_decompress_inmem's (out_end - out_p) +
			// previous_size would let a damaged block write previous_size bytes past out_size.
			const int size = (service == NULL) ?
			    lzsa_decompressor_expand_block_v2(in_p, (int)block_size,
			    out_p - previous_size, previous_size, (int)(out_end - out_p)) :
			    lzsa_decompressor_expand_block_v2_service(in_p, (int)block_size,
			    out_p - previous_size, previous_size, (int)(out_end - out_p), service, step);

			if (size < 0) {
				return -1;
			}
			out_p += size;
			previous_size = size;
		} else {
			if ((out_p + block_size) > out_end) {
				return -1;
			}
			if (service == NULL) {
				(void)memcpy(out_p, in_p, block_size);
			} else {
				// A block that didn't compress is up to 64 KB: copied a step at a time.
				for (uint32_t done = 0; done < block_size; done += step) {
					const uint32_t left = block_size - done;

					service();
					(void)memcpy(out_p + done, in_p + done, (left < step) ? left : step);
				}
			}
			out_p += block_size;
		}

		in_p += block_size;
	}

	return (int32_t)(out_p - (unsigned char *)out);
}

int32_t
bcl_lzsa2_decompress(const void *in, void *out, uint32_t in_size, uint32_t out_size)
{
	return _decompress(in, out, in_size, out_size, NULL, 0);
}

int32_t
bcl_lzsa2_decompress_service(const void *in, void *out, uint32_t in_size, uint32_t out_size, bcl_service_t service,
    uint32_t step)
{
	if (service == NULL || step == 0) {
		return -1;
	}
	return _decompress(in, out, in_size, out_size, service, step);
}
