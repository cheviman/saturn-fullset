/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _BCL_H_
#define _BCL_H_

/**
 * @file
 * @brief Decompressors (Huffman, PRS, LZ, RLE, LZ4 and LZSA2), the same on the SH-2 and in the host tool satpack, and a
 * quick LZ4 compressor for the console (#1259). A stronger one, for a saved game, is state_pack.h.
 */

#include <stdint.h>

/* Not sys/cdefs.h's __BEGIN_DECLS: the host tool satpack (tools/pack, #34) compiles these decoders too, to check
 * every stream it writes, and MSVC has no sys/cdefs.h. */
#ifdef __cplusplus
extern "C" {
#endif

/// @defgroup BCL BCL

/// @addtogroup BCL
/// @{

/// @brief Decompress a block of Huffman-coded data.
///
/// @param[in]  in       The input buffer.
/// @param[out] out      The output buffer.
/// @param      in_size  The size of the input buffer in bytes.
/// @param      out_size The size of the output buffer in bytes.
///
/// ### Example
/// @code{.c}
/// extern uint8_t packed[];	// Huffman-coded data loaded from the disc
/// extern uint32_t packed_size;
/// uint8_t buffer[4096];
/// bcl_huffman_decompress(packed, buffer, packed_size, sizeof buffer);
/// @endcode
extern void bcl_huffman_decompress(uint8_t *in, uint8_t *out, uint32_t in_size,
    uint32_t out_size);

/// @brief Decompress a block of data using PRS.
///
/// @param[in]  in      The input buffer.
/// @param[out] out     The output buffer.
///
/// ### Example
/// @code{.c}
/// extern uint8_t packed[];	// PRS-coded data loaded from the disc
/// uint8_t buffer[4096];
/// bcl_prs_decompress(packed, buffer);
/// @endcode
extern void bcl_prs_decompress(void *in, void *out);

/// @brief Decompress a block of data using LZ77.
///
/// @param[in]  in      The input buffer.
/// @param[out] out     The output buffer.
/// @param      in_size Size of input buffer in bytes.
///
/// ### Example
/// @code{.c}
/// extern uint8_t packed[];	// LZ77-coded data loaded from the disc
/// extern uint32_t packed_size;
/// uint8_t buffer[4096];
/// bcl_lz_decompress(packed, buffer, packed_size);
/// @endcode
extern void bcl_lz_decompress(uint8_t *in, uint8_t *out, uint32_t in_size);

/// @brief Decompress a block of data using RLE.
///
/// @param[in]  in      The input buffer.
/// @param[out] out     The output buffer.
/// @param      in_size The size of the input buffer in bytes.
///
/// ### Example
/// @code{.c}
/// extern uint8_t packed[];	// RLE-coded data loaded from the disc
/// extern uint32_t packed_size;
/// uint8_t buffer[4096];
/// bcl_rle_decompress(packed, buffer, packed_size);
/// @endcode
extern void bcl_rle_decompress(uint8_t *in, uint8_t *out, uint32_t in_size);

/// @brief Decompress a block of LZ4 data (the block format, no frame), with a
/// decoder of ours (#950). The bytes it writes and the blocks it refuses are
/// those of LZ4 1.10.0's LZ4_decompress_safe(), with -1 wherever that one
/// returns a negative value; like it, it takes a few blocks the format forbids
/// (a match with offset 0 gives zeros). Nothing past in_size is read.
///
/// @param[in]  in       The input buffer.
/// @param[out] out      The output buffer.
/// @param      in_size  The size of the input buffer in bytes.
/// @param      out_size The size of the output buffer in bytes: nothing is
///                      written past it.
///
/// @returns The bytes written, or -1 when the input is not a valid block or
///          its output does not fit.
///
/// ### Example
/// @code{.c}
/// extern uint8_t packed[];	// an LZ4 block loaded from the disc
/// extern uint32_t packed_size;
/// uint8_t buffer[4096];
/// int32_t written = bcl_lz4_decompress(packed, buffer, packed_size, sizeof buffer);
/// if (written < 0) {
/// 	return;	// not an LZ4 block, or more than buffer holds
/// }
/// @endcode
extern int32_t bcl_lz4_decompress(const void *in, void *out, uint32_t in_size,
    uint32_t out_size);

/// @brief The bytes of memory bcl_lz4_compress() works in.
#define BCL_LZ4_COMPRESS_WORK_SIZE	8192

/// @brief The most an LZ4 block of size bytes takes, when nothing in them repeats.
#define BCL_LZ4_COMPRESS_BOUND(size)	((size) + ((size) / 255) + 16)

/// @brief Compress a block of data to LZ4 (the block format, no frame), on the console: quick, and with little memory
/// (#1259). bcl_lz4_decompress() reads it, and so does any LZ4 decoder. The block is the same on the console and on a
/// PC. It says neither its size nor that it is whole: the program keeps the size, and a sum if the block can be
/// damaged, as in the backup memory.
///
/// @param[in]  in       The bytes to compress.
/// @param[out] out      Where the block goes; not over in.
/// @param      in_size  The bytes of in.
/// @param      out_size The size of the output buffer in bytes: nothing is written past it.
///                      BCL_LZ4_COMPRESS_BOUND(in_size) is always enough.
/// @param      work     BCL_LZ4_COMPRESS_WORK_SIZE bytes, aligned to 2.
///
/// @returns The block's bytes, or -1 when it doesn't fit in out_size.
///
/// ### Example
/// @code{.c}
/// static uint16_t work[BCL_LZ4_COMPRESS_WORK_SIZE / 2];
/// static uint8_t level[4096];
/// static uint8_t packed[BCL_LZ4_COMPRESS_BOUND(sizeof level)];
/// const int32_t size = bcl_lz4_compress(level, packed, sizeof level, sizeof packed, work);
/// @endcode
extern int32_t bcl_lz4_compress(const void *in, void *out, uint32_t in_size,
    uint32_t out_size, void *work);

/// @brief What bcl_lz4_decompress_service() and bcl_lzsa2_decompress_service()
/// call as they unpack.
typedef void (*bcl_service_t)(void);

/// @brief bcl_lz4_decompress(), which also calls service every step bytes of
/// output or so, so the program can do something else that can't wait
/// meanwhile, such as keep a sound that plays from the disc going (fs_load(),
/// #34, #394). Two calls are three steps of output apart at the most, and a
/// few bytes, however long the block's matches and literal runs are. The bytes
/// it writes and what it returns are bcl_lz4_decompress()'s.
///
/// @param service Not NULL.
/// @param step    Not 0; taken as a multiple of 8, rounded down, and no less
///                than 8.
///
/// @returns As bcl_lz4_decompress(), and -1 for a NULL service or a step of 0.
///
/// @param in The LZ4 block to unpack.
/// @param out Where the decompressed bytes go.
/// @param in_size Size of the input block, in bytes.
/// @param out_size Size of the output buffer, in bytes.
///
/// ### Example
/// @code{.c}
/// static void on_step(void)
/// {
/// 	// keep the disc stream going while the decompression runs
/// }
///
/// static void start(void)
/// {
/// 	static uint8_t out[64 * 1024];
/// 	extern const uint8_t packed[];
/// 	extern const uint32_t packed_size;
/// 	int32_t written = bcl_lz4_decompress_service(packed, out, packed_size, sizeof out,
/// 		on_step, 4096);	// on_step every 4096 bytes written
/// }
/// @endcode
extern int32_t bcl_lz4_decompress_service(const void *in, void *out,
    uint32_t in_size, uint32_t out_size, bcl_service_t service, uint32_t step);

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
///
/// ### Example
/// @code{.c}
/// extern uint8_t packed[];	// an LZSA2 stream loaded from the disc
/// extern uint32_t packed_size;
/// uint8_t buffer[4096];
/// int32_t written = bcl_lzsa2_decompress(packed, buffer, packed_size, sizeof buffer);
/// if (written < 0) {
/// 	return;	// not an LZSA2 stream, or more than buffer holds
/// }
/// @endcode
extern int32_t bcl_lzsa2_decompress(const void *in, void *out, uint32_t in_size,
    uint32_t out_size);

/// @brief bcl_lzsa2_decompress(), which also calls service every step bytes
/// of output or so, so the program can do something else that can't wait
/// meanwhile, such as keep a sound that plays from the disc going (fs_load(),
/// #394). The calls come before an LZSA2 token once the output is step bytes
/// or more past the last one, so they can be a token's output apart: a match
/// is up to 65,535 bytes. The bytes it writes and what it returns are
/// bcl_lzsa2_decompress()'s.
///
/// @param service Not NULL.
/// @param step    Not 0.
///
/// @returns As bcl_lzsa2_decompress(), and -1 for a NULL service or a step of
///          0.
///
/// @param in The LZSA2 stream to unpack.
/// @param out Where the decompressed bytes go.
/// @param in_size Size of the input stream, in bytes.
/// @param out_size Size of the output buffer, in bytes.
///
/// ### Example
/// @code{.c}
/// static void on_step(void)
/// {
/// 	// keep the disc stream going while the decompression runs
/// }
///
/// static void start(void)
/// {
/// 	static uint8_t out[64 * 1024];
/// 	extern const uint8_t packed[];
/// 	extern const uint32_t packed_size;
/// 	int32_t written = bcl_lzsa2_decompress_service(packed, out, packed_size, sizeof out,
/// 		on_step, 4096);	// on_step every 4096 bytes written
/// }
/// @endcode
extern int32_t bcl_lzsa2_decompress_service(const void *in, void *out,
    uint32_t in_size, uint32_t out_size, bcl_service_t service, uint32_t step);

/// @}

#ifdef __cplusplus
}
#endif

#endif /* _BCL_H_ */
