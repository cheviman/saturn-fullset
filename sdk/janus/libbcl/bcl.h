/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _BCL_H_
#define _BCL_H_

#include <stdint.h>

/* Not sys/cdefs.h's __BEGIN_DECLS: the host tool satpack (tools/pack, #34) compiles these decoders too, to check
 * every stream it writes, and MSVC has no sys/cdefs.h. */
#ifdef __cplusplus
extern "C" {
#endif

/// @defgroup BCL BCL

/// @addtogroup BCL
/// @{

/// @brief Decompress a block of data using RLE.
///
/// @param[in]  in       The input buffer.
/// @param[out] out      The output buffer.
/// @param      in_size  The size of the input buffer in bytes.
/// @param      out_size The size of the output buffer in bytes.
extern void bcl_huffman_decompress(uint8_t *in, uint8_t *out, uint32_t in_size,
    uint32_t out_size);

/// @brief Decompress a block of data using PRS.
///
/// @param[in]  in      The input buffer.
/// @param[out] out     The output buffer.
extern void bcl_prs_decompress(void *in, void *out);

/// @brief Decompress a block of data using LZ77.
///
/// @param[in]  in      The input buffer.
/// @param[out] out     The output buffer.
/// @param      in_size Size of input buffer in bytes.
extern void bcl_lz_decompress(uint8_t *in, uint8_t *out, uint32_t in_size);

/// @brief Decompress a block of data using RLE.
///
/// @param[in]  in      The input buffer.
/// @param[out] out     The output buffer.
/// @param      in_size The size of the input buffer in bytes.
extern void bcl_rle_decompress(uint8_t *in, uint8_t *out, uint32_t in_size);

/// @brief Decompress a block of LZ4 data (the block format, no frame), with the
/// reference decoder (lz4/lz4.c, LZ4 1.10.0, BSD-2-Clause, #34).
///
/// @param[in]  in       The input buffer.
/// @param[out] out      The output buffer.
/// @param      in_size  The size of the input buffer in bytes.
/// @param      out_size The size of the output buffer in bytes: nothing is
///                      written past it.
///
/// @returns The bytes written, or -1 when the input is not a valid block or
///          its output does not fit.
extern int32_t bcl_lz4_decompress(const void *in, void *out, uint32_t in_size,
    uint32_t out_size);

/// @brief Decompress an LZSA2 stream (its frame and its blocks), with the
/// reference block decoder (lzsa/expand_block_v2.c, LZSA 1.4.1, zlib, #34).
///
/// @param[in]  in       The input buffer.
/// @param[out] out      The output buffer.
/// @param      in_size  The size of the input buffer in bytes.
/// @param      out_size The size of the output buffer in bytes: nothing is
///                      written past it.
///
/// @returns The bytes written, or -1 when the input is not a valid LZSA2
///          stream or its output does not fit.
extern int32_t bcl_lzsa2_decompress(const void *in, void *out, uint32_t in_size,
    uint32_t out_size);

/// @}

#ifdef __cplusplus
}
#endif

#endif /* _BCL_H_ */
