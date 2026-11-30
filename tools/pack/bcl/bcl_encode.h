/**
 *    Name:         bcl_encode.h
 *    Description:  libbcl's four compressors (Marcus Geelnard's LZ77, RLE and Huffman, zlib licence; fuzziqer's
 *                  PRS, no licence written, credited), the host's half of the formats the SDK's libbcl decodes.
 *    Version:      0.1.0
 *    Created:      29-11-2026
 *    Modified:     29-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef BCL_ENCODE_H
#define BCL_ENCODE_H

#include <stddef.h>
#include <stdint.h>

// Each returns the bytes written to out, 0 when it failed. None takes out's size, so out must hold the worst
// case: PRS writes a control bit for every literal byte, 9/8 of the input, and the files give no bound for the
// others //? (BCL's own manual is not in the repository). satpack (satpack.c) gives each twice the input and
// more, and decodes every stream it writes.
int bcl_lz_compress(uint8_t *in, uint8_t *out, uint32_t in_size, uint32_t max_offset);
int bcl_rle_compress(const void *in, void *out, size_t in_size);
int bcl_huffman_compress(uint8_t *in, uint8_t *out, uint32_t in_size);
uint32_t bcl_prs_compress(void *in, void *dest, uint32_t size);

#endif /* BCL_ENCODE_H */
