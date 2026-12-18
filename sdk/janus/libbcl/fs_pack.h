/**
 *    Name:         fs_pack.h
 *    Description:  A packed file on the disc (#34): the 16-byte header `satpack file` writes before the stream and
 *                  fs_load() reads, and the one format both use. Shared by the SH-2 (fs_load.c) and the host
 *                  (tools/pack/satpack.c), so it takes nothing but <stdint.h>.
 *    Version:      0.1.2
 *    Created:      29-11-2026
 *    Modified:     18-12-2026 (0.1.2: an example for every function, #44);
 *                  13-12-2026 (0.1.1: a doc comment for every public name, #44);
 *                  30-11-2026 (the comment on FS_PACK_FORMAT: the console's run of 0.2.1, the decision, #324)
 *    Author:       Sebastian Toyos
 *
 *    Why a header of its own (docs/decisions.md, under the LZSA2 entry): an LZSA2 stream doesn't say how many bytes
 *    it gives, and fs_load() must know that before it writes one, to refuse a destination too small. The header
 *    makes each file say it by itself, so a program needs no table from the build (which would tie its binary to
 *    the data's build), and the 16 bytes cost a sector only when a stream ends within 16 bytes of one.
 *
 *    All the words are big-endian, the SH-2's order, written byte by byte so the host's order doesn't matter:
 *
 *    	offset	size	field
 *    	0	3	FS_PACK_MAGIC, "SPK"
 *    	3	1	FS_PACK_VERSION
 *    	4	1	the format: one of FS_PACK_FORMAT_
 *    	5	1	the stream's CRC-8 (Janus's crc_calculate: polynomial 0x07, initial 0, not reflected, no final
 *    			XOR): a CRC of degree 8 sees every damage confined to 8 consecutive bits, so every byte
 *    			changed alone in the stream (#34's flipped byte)
 *    	6	2	zero: a header with these set is of a later version
 *    	8	4	the file's size unpacked
 *    	12	4	the stream's size: the file's size on the disc less FS_PACK_HEADER_SIZE
 *    	16	...	the stream, as `satpack <format>` writes it alone
 */

/**
 * @file
 * @brief A packed file on the disc (#34): the 16-byte header `satpack file` writes before the stream and fs_load()
 * reads, and the one format both use. Shared by the SH-2 (fs_load.c) and the host (tools/pack/satpack.c), so it takes
 * nothing but <stdint.h>.
 */

#ifndef _FS_PACK_H_
#define _FS_PACK_H_

#include <stdint.h>

/** The size in bytes of the packed file's header, written before the stream by satpack and read by fs_load(). */
#define FS_PACK_HEADER_SIZE		16

#define FS_PACK_MAGIC_0			0x53	/**< 'S' */
#define FS_PACK_MAGIC_1			0x50	/**< 'P' */
#define FS_PACK_MAGIC_2			0x4B	/**< 'K' */
#define FS_PACK_VERSION			1	/**< the format's version: fs_load() takes no other as packed */

/** Byte offset of the three-byte magic "SPK" in the header. */
#define FS_PACK_OFFSET_MAGIC		0
/** Byte offset of the one-byte format version in the header. */
#define FS_PACK_OFFSET_VERSION		3
/** Byte offset of the one-byte compression format in the header. */
#define FS_PACK_OFFSET_FORMAT		4
/** Byte offset of the one-byte CRC-8 of the stream in the header. */
#define FS_PACK_OFFSET_CRC		5
/** Byte offset of the two reserved zero bytes in the header; a header with these nonzero belongs to a later version. */
#define FS_PACK_OFFSET_ZERO		6
/** Byte offset of the four-byte unpacked file size in the header. */
#define FS_PACK_OFFSET_SIZE		8
/** Byte offset of the four-byte compressed stream size in the header. */
#define FS_PACK_OFFSET_STREAM_SIZE	12

/** The formats a packed file may hold: only decoders that take the output's size, so a damaged stream can't write
 * past the destination (docs/decisions.md: libbcl's RLE, LZ77, Huffman and PRS take none). */
#define FS_PACK_FORMAT_LZSA2		1
/** The LZ4 compression format, one of the two formats a packed file may hold. */
#define FS_PACK_FORMAT_LZ4		2

/** The format the build packs COMPRESSED files in and fs_load() unpacks: LZSA2, provisionally (docs/decisions.md,
 * #34): the console's runs (29-11 and 30-11-2026) keep it for its stream size while the load on the console's own
 * drive isn't measured (#34); LZ4 if that drive loads it faster. Changing it is this line: satpack and fs_load()
 * both follow it. */
#define FS_PACK_FORMAT			FS_PACK_FORMAT_LZSA2

/**
 * A big-endian word of a header, read byte by byte.
 *
 * @param p Pointer to the four bytes of the big-endian word.
 * @return The word as a 32-bit value, byte 0 as the most significant.
 *
 * ### Example
 * @code{.c}
 * extern uint8_t header[FS_PACK_HEADER_SIZE];
 * uint32_t size = fs_pack_word_get(&header[FS_PACK_OFFSET_SIZE]);
 * @endcode
 */
static inline uint32_t
fs_pack_word_get(const uint8_t *p)
{
	return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

#endif /* _FS_PACK_H_ */
