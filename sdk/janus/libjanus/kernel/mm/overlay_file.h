/**
 *    Name:         overlay_file.h
 *    Description:  An overlay's file on the disc (#905): the 32-byte header the link and `satpack overlay` write at the
 *                  start of `<NAME>.OVL`, which overlay_load() checks. Shared by the SH-2 (overlay.c), the linker
 *                  script saturn.cmake writes, and the host (tools/pack/satpack.c), so it takes nothing but <stdint.h>.
 *    Version:      0.1.1
 *    Created:      21-12-2026
 *    Modified:     30-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The header is the first 32 bytes of the overlay's own section, linked at the start of the region like the rest
 *    of it: the file is read into the region whole, in one read from its first sector, and checked there before the
 *    program can call into it. The link writes what it knows (the magic, the version, the overlay's index); after the
 *    link, satpack overlay writes what only the finished link knows (the size, the build id, the CRC), so the program
 *    and its files are tied to one link and a file of another build is refused.
 *
 *    All the words are big-endian, the SH-2's order, written byte by byte so the host's order doesn't matter:
 *
 *    	offset	size	field
 *    	0	4	OVERLAY_FILE_MAGIC, "JOVL"                                 (the link)
 *    	4	1	OVERLAY_FILE_VERSION                                       (the link)
 *    	5	1	the overlay's index in the program's table, 0 on          (the link)
 *    	6	1	the CRC-8 of the bytes after the header (Janus's crc_calculate: polynomial 0x07, initial 0, not
 *    			reflected, no final XOR, as fs_pack.h's stream CRC)    (satpack)
 *    	7	1	zero: a header with it set is of a later version
 *    	8	4	the file's size, the header included                     (satpack)
 *    	12	20	the link's build id (saturn_build_id.cmake): the program carries the same 20 bytes (satpack)
 *    	32	...	the overlay's code and data, as linked at the region's start plus 32
 */

/**
 * @file
 * @brief An overlay's file on the disc (#905): the 32-byte header at the start of `<NAME>.OVL`, which the link and
 * `satpack overlay` write and overlay_load() checks. Shared by the SH-2 and the host, so it takes nothing but
 * <stdint.h>.
 */

#ifndef _MM_OVERLAY_FILE_H_
#define _MM_OVERLAY_FILE_H_

#include <stdint.h>

/** The size in bytes of an overlay file's header, which is also the start of the overlay in its region. */
#define OVERLAY_FILE_HEADER_SIZE	32

/** The header's first word, "JOVL" in ASCII, big-endian. The linker script writes it with LONG (). */
#define OVERLAY_FILE_MAGIC		0x4A4F564CUL
/** The format's version: overlay_load() takes no other. */
#define OVERLAY_FILE_VERSION		1

/** Byte offset of the four-byte magic "JOVL". */
#define OVERLAY_FILE_OFFSET_MAGIC	0
/** Byte offset of the one-byte version. */
#define OVERLAY_FILE_OFFSET_VERSION	4
/** Byte offset of the one-byte index of the overlay in its program's table. */
#define OVERLAY_FILE_OFFSET_INDEX	5
/** Byte offset of the one-byte CRC-8 of the bytes after the header. */
#define OVERLAY_FILE_OFFSET_CRC		6
/** Byte offset of the reserved zero byte. */
#define OVERLAY_FILE_OFFSET_ZERO	7
/** Byte offset of the four-byte size of the file, the header included. */
#define OVERLAY_FILE_OFFSET_SIZE	8
/** Byte offset of the link's 20-byte build id. */
#define OVERLAY_FILE_OFFSET_BUILD_ID	12
/** The size in bytes of the build id, a SHA-1: ld's --build-id=sha1 note, rewritten by saturn_build_id.cmake. */
#define OVERLAY_FILE_BUILD_ID_SIZE	20

/** A GNU build-id note's own header before the id: its name's size, the id's size and its type, a word each, and
 * the name "GNU" with its NUL (the ELF specification's note layout; ld writes it with --build-id). The id follows. */
#define OVERLAY_FILE_NOTE_ID_OFFSET	16

/**
 * A big-endian word of a header, read byte by byte.
 *
 * @param p Pointer to the four bytes of the big-endian word.
 * @return The word as a 32-bit value, byte 0 as the most significant.
 *
 * ### Example
 * @code{.c}
 * extern const uint8_t header[OVERLAY_FILE_HEADER_SIZE];
 * uint32_t size = overlay_file_word_get(&header[OVERLAY_FILE_OFFSET_SIZE]);
 * @endcode
 */
static inline uint32_t
overlay_file_word_get(const uint8_t *p)
{
	return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

#endif /* _MM_OVERLAY_FILE_H_ */
