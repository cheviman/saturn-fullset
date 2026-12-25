/**
 *    Name:         jsym.h
 *    Description:  The symbol table a program carries for its crash screen: what satsym writes from the
 *                  ELF and what the console reads, in one place so the two can't drift apart.
 *    Version:      0.3.0
 *    Created:      18-11-2026
 *    Modified:     02-12-2026 (#398: the inlined calls)
 *    Author:       Sebastian Toyos
 */

#ifndef JANUS_JSYM_H
#define JANUS_JSYM_H

#include <stdbool.h>
#include <stdint.h>

// The table is big-endian (the SH-2's order) and every block starts 4-byte aligned. Offsets count
// from the start of the table.
//
// Header, 56 bytes:
//	 0	'J' 'S' 'Y' 'M'
//	 4	u16 version (JSYM_VERSION)
//	 6	u16 0
//	 8	u32 function count
//	12	u32 offset of the functions: JSYM_FUNCTION_SIZE bytes each, sorted by start, not overlapping
//	16	u32 file count
//	20	u32 offset of the files: one u32 each, the offset of its path in the strings
//	24	u32 offset of the strings: NUL-terminated, each one once
//	28	u32 size of the strings
//	32	u32 offset of the line rows
//	36	u32 size of the line rows
//	40	u32 offset of the unwind rows
//	44	u32 size of the unwind rows
//	48	u32 offset of the inline rows
//	52	u32 size of the inline rows
//
// A function, 24 bytes: u32 start, u32 size, u32 name (offset in the strings), u32 its line rows
// (offset in the line rows, or JSYM_NONE), u32 its unwind rows (offset in the unwind rows, or
// JSYM_NONE), u32 its inline rows (offset in the inline rows, or JSYM_NONE).
//
// A function's line rows: ULEB128 count, then count rows of ULEB128 (address delta << 1 | new file),
// the ULEB128 file index when new file is set, and SLEB128 line delta. The state starts at the
// function's start with line 0 and no file, so the first row always names its file. A row holds from
// its address to the next row's, or to the end of the function. Line 0 means the compiler gave that
// code no source line (DWARF's line 0).
//
// A function's unwind rows: ULEB128 count, then count rows of ULEB128 address delta (the first from the
// function's start), ULEB128 (CFA offset << 1 | the CFA is r14, not r15), SLEB128 the offset from the
// CFA where PR was saved, and SLEB128 the offset from the CFA where r14 was saved. 0 means not saved:
// a save always lands below the CFA (the stack grows down from it), so 0 is never a real slot.
//
// A function's inline rows (#398), the calls GCC inlined into it, from DWARF's DW_TAG_inlined_subroutine: ULEB128
// count, then count calls, each one after the call it is inside of: ULEB128 that call's index + 1 (0: it is in the
// function itself), ULEB128 the inlined function's name (offset in the strings), ULEB128 the line of the call (0:
// none) and, when it isn't 0, ULEB128 its file index, then ULEB128 the number of ranges and for each ULEB128 its
// start (from the function's start) and ULEB128 its size. An address is in the call with the smallest range that
// holds it (the later call when two are as small), as binutils' addr2line picks it; the calls around it are its
// call's, its call's call's and so on.

#define JSYM_VERSION		2u
#define JSYM_HEADER_SIZE	56u
#define JSYM_FUNCTION_SIZE	24u
#define JSYM_NONE		0xFFFFFFFFu

// A table embedded in a program (satsym embed) goes at the end of its binary, at the address of JSYM_EMBED_END, and
// the program starts its heap after it. Its size, a multiple of JSYM_EMBED_ALIGN, and its sum go in the program's
// JSYM_EMBED_SYMBOL: the mark, u32 size, u32 sum. The size is 0 in a program with no table.
#define JSYM_EMBED_SYMBOL	"___crash_symbols"
// What the link of a program with a table asks ld for (--undefined), so that this reader is in it (#1033).
#define JSYM_LINK_SYMBOL	"_jsym_open"
#define JSYM_EMBED_END		"___end"
#define JSYM_EMBED_MARK		{ 'J', 'S', 'E', 'M' }
#define JSYM_EMBED_ALIGN	16u

typedef struct jsym {
	const uint8_t *table;
	uint32_t size;
} jsym_t;

typedef struct jsym_where {
	const char *function;		// the symbol whose code covers the address
	uint32_t function_start;
	uint32_t function_size;
	const char *file;		// NULL when the address has no source line
	uint32_t line;			// 0 when the address has no source line
} jsym_where_t;

// A function inlined at an address, and where it was called from: a line of the function it was inlined into.
typedef struct jsym_inline {
	const char *function;
	const char *file;		// NULL when the table has no line for the call
	uint32_t line;			// 0 when the table has no line for the call
} jsym_inline_t;

typedef struct jsym_rule {
	bool cfa_r14;			// the CFA is r14 + cfa_offset, not r15 + cfa_offset
	uint32_t cfa_offset;
	int32_t pr_offset;		// PR was saved at CFA + pr_offset; 0: PR still holds it
	int32_t r14_offset;		// r14 was saved at CFA + r14_offset; 0: r14 unchanged
} jsym_rule_t;

// What says whether a table is still as it was written: FNV-1a, 32 bits.
uint32_t jsym_sum(const void *table, uint32_t size);

// Checks the header and that every block lies inside size; false when it doesn't. The crash screen
// reads a table from memory a crashed program may have overwritten, so nothing past this trusts it:
// every later read is bounds-checked too.
bool jsym_open(jsym_t *sym, const void *table, uint32_t size);

// The function and source line of an address; false when no function covers it.
bool jsym_where(const jsym_t *sym, uint32_t address, jsym_where_t *out);

// The functions inlined at an address, innermost first (#398). Level 0 is the one whose code is at the address:
// jsym_where's file and line are its own. Its file and line here are those of its call, in the function of the next
// level, or in jsym_where's function when there is no next level. False when fewer than level + 1 calls hold the
// address.
bool jsym_inline(const jsym_t *sym, uint32_t address, uint32_t level, jsym_inline_t *out);

// How to find the caller's frame from an address; false when its function has no unwind rows.
bool jsym_rule(const jsym_t *sym, uint32_t address, jsym_rule_t *out);

#endif
