/**
 *    Name:         program_file.h
 *    Description:  A program's file on the disc (#1138): the 48-byte header `satsym program` writes at the start of
 *                  `<NAME>.PRG`, which program_exec() checks. Shared by the SH-2 (program.c) and the host
 *                  (tools/sym/program.c), so it takes nothing but <stdint.h>.
 *    Version:      0.1.0
 *    Created:      28-12-2026
 *    Modified:     28-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The file is the program's binary, the one a disc has as A.BIN, without its longest run of zeros: a program's
 *    variables may leave hundreds of KB of them in it, which the drive would read and the buffer would have to hold. The
 *    loader writes them again. The first part goes to the load address, the zeros after it and the second part after them.
 *
 *    All the words are big-endian, the SH-2's order, written byte by byte so the host's order doesn't matter:
 *
 *    	offset	size	field
 *    	0	4	PROGRAM_FILE_MAGIC, "JPRG"
 *    	4	1	PROGRAM_FILE_VERSION
 *    	5	1	the CRC-8 of the bytes from offset 8 to the end (Janus's crc_calculate: polynomial 0x07, initial 0, not
 *    			reflected, no final XOR, as overlay_file.h's)
 *    	6	2	zero: a header with them set is of a later version
 *    	8	4	the file's size, the header included
 *    	12	4	the load address, in high work RAM
 *    	16	4	the entry
 *    	20	4	the first part's bytes
 *    	24	4	the zeros' bytes
 *    	28	4	the second part's bytes, 0 for none
 *    	32	4	where the message goes (program_message.c's variable), 0 in a program that takes none
 *    	36	4	the most bytes of a message it takes
 *    	40	8	zero
 *    	48	...	the first part, and right after it the second
 *
 *    The load address and the three sizes are multiples of 4: the build fills the binary's last word.
 */

/**
 * @file
 * @brief A program's file on the disc (#1138): the 48-byte header at the start of `<NAME>.PRG`, which `satsym program`
 * writes and program_exec() checks. Shared by the SH-2 and the host, so it takes nothing but <stdint.h>.
 */

#ifndef _KERNEL_SYS_PROGRAM_FILE_H_
#define _KERNEL_SYS_PROGRAM_FILE_H_

#include <stdint.h>

/** The size in bytes of a program file's header. */
#define PROGRAM_FILE_HEADER_SIZE	48

/** The header's first word, "JPRG" in ASCII, big-endian. */
#define PROGRAM_FILE_MAGIC		0x4A505247UL
/** The format's version: program_exec() takes no other. */
#define PROGRAM_FILE_VERSION		1

/** Byte offset of the four-byte magic. */
#define PROGRAM_FILE_OFFSET_MAGIC	0
/** Byte offset of the one-byte version. */
#define PROGRAM_FILE_OFFSET_VERSION	4
/** Byte offset of the one-byte CRC-8 of what follows PROGRAM_FILE_CRC_START. */
#define PROGRAM_FILE_OFFSET_CRC		5
/** Byte offset of two reserved zero bytes. */
#define PROGRAM_FILE_OFFSET_ZERO	6
/** Byte offset of the file's size, the header included. */
#define PROGRAM_FILE_OFFSET_SIZE	8
/** Byte offset of the load address. */
#define PROGRAM_FILE_OFFSET_LOAD	12
/** Byte offset of the entry's address. */
#define PROGRAM_FILE_OFFSET_ENTRY	16
/** Byte offset of the first part's size. */
#define PROGRAM_FILE_OFFSET_FIRST	20
/** Byte offset of the zeros' size. */
#define PROGRAM_FILE_OFFSET_ZEROS	24
/** Byte offset of the second part's size. */
#define PROGRAM_FILE_OFFSET_SECOND	28
/** Byte offset of the message's address. */
#define PROGRAM_FILE_OFFSET_MESSAGE	32
/** Byte offset of the most bytes of a message. */
#define PROGRAM_FILE_OFFSET_ROOM	36

/** Where the bytes the CRC-8 covers start. */
#define PROGRAM_FILE_CRC_START		8

/** The variable a message is written in (program_message.c), as the ELF names it: two words, the flags and the message's
 * size, both 0 in the file, and then its bytes. */
#define PROGRAM_FILE_MESSAGE_SYMBOL	"___janus_program_message"
/** The bytes of those two words. */
#define PROGRAM_FILE_MESSAGE_HEADER_SIZE	8
/** The flag of a program started with the picture kept. */
#define PROGRAM_FILE_FLAG_PICTURE_KEPT	0x00000001UL

/**
 * A big-endian word of a header, read byte by byte.
 *
 * @param p Pointer to the four bytes of the big-endian word.
 * @return The word as a 32-bit value, byte 0 as the most significant.
 *
 * ### Example
 * @code{.c}
 * extern const uint8_t header[PROGRAM_FILE_HEADER_SIZE];
 * uint32_t load = program_file_word_get(&header[PROGRAM_FILE_OFFSET_LOAD]);
 * @endcode
 */
static inline uint32_t
program_file_word_get(const uint8_t *p)
{
	return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

#endif /* _KERNEL_SYS_PROGRAM_FILE_H_ */
