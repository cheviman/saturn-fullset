/**
 *    Name:         lwram_sections.h
 *    Description:  sdk/tests/lwram_sections' values (#502, #532), which main.c writes and checks and
 *                  lwram_sections.py names: arbitrary, each a value low work RAM or high work RAM won't hold by chance.
 *    Version:      0.2.0
 *    Created:      07-12-2026
 *    Modified:     08-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef LWRAM_SECTIONS_H
#define LWRAM_SECTIONS_H

#define LWRAM_SECTIONS_WORDS		4
#define LWRAM_SECTIONS_RODATA_0		0xC0DE0001UL
#define LWRAM_SECTIONS_RODATA_1		0xC0DE0002UL
#define LWRAM_SECTIONS_RODATA_2		0xC0DE0003UL
#define LWRAM_SECTIONS_RODATA_3		0xC0DE0004UL
#define LWRAM_SECTIONS_DATA_0		0x5A000001UL
#define LWRAM_SECTIONS_DATA_1		0x5A000002UL
#define LWRAM_SECTIONS_DATA_2		0x5A000003UL
#define LWRAM_SECTIONS_DATA_3		0x5A000004UL

// What user_early_init writes over the data and the zeroed data before the loader runs.
#define LWRAM_SECTIONS_FILL		0xA5A5A5A5UL
// .lwram.bss's array: 1 KB, so its zeroing is a loop over more than a line or two of the cache.
#define LWRAM_SECTIONS_BSS_WORDS	256
// The zeroed array placed by name (#532): 16 KB, so LWRAM.BIN would grow by four of its sectors (2048 bytes of
// data each, ISO 9660's mode 1) if its zeros were in the file, as they are in the as_data control.
#define LWRAM_SECTIONS_ZEROED_WORDS	4096

#define LWRAM_SECTIONS_ADD_A		2
#define LWRAM_SECTIONS_ADD_B		3
#define LWRAM_SECTIONS_ADD_SUM		(LWRAM_SECTIONS_ADD_A + LWRAM_SECTIONS_ADD_B)

#define LWRAM_SECTIONS_TABLE_SIZE	8
#define LWRAM_SECTIONS_TABLE		3, 5, 7, 11, 13, 17, 19, 23
// lwram_sections_by_name_mul(6): the table's sixth entry, 19, times 6.
#define LWRAM_SECTIONS_MUL_X		6
#define LWRAM_SECTIONS_MUL_RESULT	(19 * LWRAM_SECTIONS_MUL_X)

// lwram_malloc's block: any size the heap holds.
#define LWRAM_SECTIONS_BLOCK		64

#endif /* LWRAM_SECTIONS_H */
