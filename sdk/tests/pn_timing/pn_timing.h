/**
 *    Name:         pn_timing.h
 *    Description:  #648's probe: the cases and the screen's layout, read by main.c and by pn_timing.py, which
 *                  parses these #define lines (an integer or a string each, no comment after the value): one
 *                  place for both.
 *
 *                  The question. ST-058-R2 p. 33 (Figure 3.3) reads pattern names from two banks at most in a
 *                  cycle, one of VRAM-A0 and B0 and one of A1 and B1. When both banks of a pair hold pattern name
 *                  reads at the same timing, the console (#342; 648a and 648b, photos of 10-12-2026,
 *                  docs/decisions.md) draws nothing of the A bank's screen, and the B bank's screen draws the
 *                  page at the OR, or the sum, of the two pages' offsets: 4000H with 8000H is C000H either way.
 *                  The A1/B1 pair reads B1, the B screen's own bank (648b's page 1 on its first pass); the A0/B0
 *                  pair, B0 or A1. This disc (648c) asks the two: offsets that share a bit, where the OR and the
 *                  sum differ, and the A0/B0 pair where B0 and A1 both hold a page. And 648b's page 12, the
 *                  adjacent timings the other way, which no photo shows.
 *
 *                  The pages. A bank is eight slots of 16 KB, one 64 x 64 page of 2-word pattern names each. In
 *                  every case slots 1 to 6 of every bank hold a tag page: blank but for one block, in the grid's
 *                  column s - 1 and row b for slot s of bank b, a checker of bank b's colour (A0 red, A1 green, B0
 *                  cyan, B1 yellow). So the block on the screen says which page a screen read: the bank by its
 *                  row and colour, the slot by its column. Slot 0 is left 0 (A0's holds the character at VRAM
 *                  address 0, whose pattern names of 0 draw a magenta line every 8 lines), slot 7 holds the
 *                  characters, the same in every bank, and nothing else. Every case writes every tag page again,
 *                  so no case depends on what an earlier one left (648b's page 1 did).
 *
 *                  Each case is a page of the disc, PN_TIMING_PAGE_FRAMES frames long, in turn: the four VRAM
 *                  cycle pattern registers' words (CYCxxL in the upper half, CYCxxU in the lower, T0 in the top
 *                  nibble, Table 3.5 p. 40: 0-3 NBGk's pattern names, 4-7 NBGk's characters, F no access), the
 *                  NBGs on (bit k NBGk), SLOTS (a nibble an NBG, NBG0 in the top one: the slot of its page in
 *                  the bank of its pattern name reads) and CHARS (a nibble a bank, A0 in the top one: the bank of
 *                  the characters the tag pages of that bank point at, the bank of the character reads of the
 *                  screen that may draw them). VRAM is divided in four banks (RAMCTL 0300H) and every NBG is a
 *                  cell screen of 256 colours, 1 x 1 cells and 2-word pattern names, so it needs one pattern name
 *                  read and two character reads (Tables 3.2 and 3.3, pp. 33-34), the character reads in Table
 *                  3.4's range (p. 34) of the pattern name read. The pairs' words are 648b's, measured.
 *
 *                  KNOWN is the console's answer, the tag pages drawn, bit 8 x b + s for slot s of bank b: -1
 *                  while it was the question. The controls: two screens at different timings of a pair draw
 *                  their own pages (648a); one screen alone does; and 648b's page 1 again, (B1, 3). The other
 *                  nine are this disc's photos of 10-12-2026 (docs/decisions.md): the OR's slot on every pair,
 *                  in B1 for A1/B1 and in B0 for A0/B0, and both pages at the adjacent timings of case 13.
 *    Version:      0.3.2
 *    Created:      10-12-2026
 *    Modified:     16-12-2026 (0.3.2: frames counted from power on with the console drive's boot, #832),
 *                  10-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef PN_TIMING_H
#define PN_TIMING_H

// The disc's name on every page, so a photo says which disc ran (two SAROO folders once ran the same disc).
#define PN_TIMING_DISC_ID "648c"

// The display: 320 x 224 (VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224), non-interlaced, so 8 timings a cycle
// (T0-T7, p. 31).
#define PN_TIMING_WIDTH 320
#define PN_TIMING_HEIGHT 224

// A page a case: 8 s at 60 Hz, then the next case; after the last, the first again.
#define PN_TIMING_PAGE_FRAMES 480

// The frames pn_timing.py reads on the native, one in the middle of each page: an SDK disc's program starts near
// frame 855 (BIOS 1.00a), and its first page then lasts PN_TIMING_PAGE_FRAMES.
#define PN_TIMING_FRAMES_FIRST 1080
#define PN_TIMING_FRAMES_STEP 480

// The slots: 16 KB each (a page), the tag pages in FIRST to LAST of every bank, the characters in CHARS.
#define PN_TIMING_SLOT_BYTES 16384
#define PN_TIMING_SLOT_FIRST 1
#define PN_TIMING_SLOT_LAST 6
#define PN_TIMING_SLOT_CHARS 7

// The grid: a tag page's block in column s - SLOT_FIRST and row b, BLOCK_W x BLOCK_H dots. Every x and y a
// multiple of 8, the cell side, and the screens are not scrolled, so a block is whole cells of its page. The last
// row ends at line 184, 40 lines above the bottom: a TV's overscan hides the edges (648b's photos lost a few lines).
#define PN_TIMING_GRID_LEFT 32
#define PN_TIMING_GRID_TOP 96
#define PN_TIMING_GRID_PITCH_X 48
#define PN_TIMING_GRID_PITCH_Y 24
#define PN_TIMING_BLOCK_W 32
#define PN_TIMING_BLOCK_H 16

// The text, drawn by the VDP1 (its frame buffer is not in VDP2 VRAM, so no cycle pattern touches it): five lines
// at the top (the disc, the case, A0 and A1's words, B0 and B1's, each NBG's page), LINE_H apart; the slots over
// the grid's columns at COLUMN_Y, the banks left of its rows at ROW_X.
#define PN_TIMING_TEXT_X 8
#define PN_TIMING_TEXT_Y 0
#define PN_TIMING_LINE_H 16
#define PN_TIMING_COLUMN_Y 80
#define PN_TIMING_ROW_X 8

// The case marker, also by the VDP1: case + 1 white squares from MARK_X, MARK_PITCH apart, for pn_timing.py.
// Thirteen squares end at 192 + 12 x 9 + 7 = 307, inside the 320 dots.
#define PN_TIMING_MARK_X 192
#define PN_TIMING_MARK_Y 4
#define PN_TIMING_MARK_SIDE 7
#define PN_TIMING_MARK_PITCH 9

// The colours, 5 bits a channel (colour RAM mode 0, RGB 5 bits each, 3.4 p. 42): bank b's hue says which
// channels it lights (4 red, 2 green, 1 blue), BRIGHT or DARK in the checker; the channels it doesn't light are
// LOW. A0 red, A1 green, B0 cyan, B1 yellow. ZERO is the dots of the character at VRAM address 0, the one a
// pattern name of 0 points to: a screen whose pattern names read as 0 draws a magenta line every 8 lines.
#define PN_TIMING_BRIGHT 31
#define PN_TIMING_DARK 16
#define PN_TIMING_LOW 4
#define PN_TIMING_HUE_A0 4
#define PN_TIMING_HUE_A1 2
#define PN_TIMING_HUE_B0 3
#define PN_TIMING_HUE_B1 6
#define PN_TIMING_HUE_ZERO 5
// Every colour RAM entry no character's dots use: grey, all three channels at this level.
#define PN_TIMING_UNUSED 12

#define PN_TIMING_CASES 13

// 1: control, a pair at different timings, as 1.003's logo (648a's page 2): NBG0's pattern names at T3 of A1
// (slot 1), NBG1's at T1 of B1 (slot 2), their characters at T2-T3 of A0 and B0. Each draws its own page:
// (A1, 1) and (B1, 2).
#define PN_TIMING_CASE1_NAME "control: N0 A1 T3, N1 B1 T1"
#define PN_TIMING_CASE1_A0 0xFF44FFFFUL
#define PN_TIMING_CASE1_A1 0xFFF0FFFFUL
#define PN_TIMING_CASE1_B0 0xFF55FFFFUL
#define PN_TIMING_CASE1_B1 0xF1FFFFFFUL
#define PN_TIMING_CASE1_ON 3
#define PN_TIMING_CASE1_SLOTS 0x1200UL
#define PN_TIMING_CASE1_CHARS 0x2022UL
#define PN_TIMING_CASE1_KNOWN 67109376

// 2: control, 648b's page 1: NBG0 at T1 of A1 (slot 1) against NBG1 at T1 of B1 (slot 2). The OR and the sum
// are both slot 3: (B1, 3).
#define PN_TIMING_CASE2_NAME "control: 648b's 1, A1 s1, B1 s2"
#define PN_TIMING_CASE2_A0 0xFF44FFFFUL
#define PN_TIMING_CASE2_A1 0xF0FFFFFFUL
#define PN_TIMING_CASE2_B0 0xFF55FFFFUL
#define PN_TIMING_CASE2_B1 0xF1FFFFFFUL
#define PN_TIMING_CASE2_ON 3
#define PN_TIMING_CASE2_SLOTS 0x1200UL
#define PN_TIMING_CASE2_CHARS 0x2022UL
#define PN_TIMING_CASE2_KNOWN 134217728

// 3-8: the same pair, its slots sharing a bit: the OR then (B1, OR), the sum (B1, sum).
// 3: slots 1 and 3: the OR 3 (NBG1's own page), the sum 4.
#define PN_TIMING_CASE3_NAME "OR/sum: A1 s1, B1 s3"
#define PN_TIMING_CASE3_A0 0xFF44FFFFUL
#define PN_TIMING_CASE3_A1 0xF0FFFFFFUL
#define PN_TIMING_CASE3_B0 0xFF55FFFFUL
#define PN_TIMING_CASE3_B1 0xF1FFFFFFUL
#define PN_TIMING_CASE3_ON 3
#define PN_TIMING_CASE3_SLOTS 0x1300UL
#define PN_TIMING_CASE3_CHARS 0x2022UL
#define PN_TIMING_CASE3_KNOWN 134217728

// 4: slots 3 and 1, the sides of 3 swapped: the OR 3 (NBG0's slot, in B1), the sum 4.
#define PN_TIMING_CASE4_NAME "OR/sum: A1 s3, B1 s1"
#define PN_TIMING_CASE4_A0 0xFF44FFFFUL
#define PN_TIMING_CASE4_A1 0xF0FFFFFFUL
#define PN_TIMING_CASE4_B0 0xFF55FFFFUL
#define PN_TIMING_CASE4_B1 0xF1FFFFFFUL
#define PN_TIMING_CASE4_ON 3
#define PN_TIMING_CASE4_SLOTS 0x3100UL
#define PN_TIMING_CASE4_CHARS 0x2022UL
#define PN_TIMING_CASE4_KNOWN 134217728

// 5: slots 2 and 3: the OR 3, the sum 5.
#define PN_TIMING_CASE5_NAME "OR/sum: A1 s2, B1 s3"
#define PN_TIMING_CASE5_A0 0xFF44FFFFUL
#define PN_TIMING_CASE5_A1 0xF0FFFFFFUL
#define PN_TIMING_CASE5_B0 0xFF55FFFFUL
#define PN_TIMING_CASE5_B1 0xF1FFFFFFUL
#define PN_TIMING_CASE5_ON 3
#define PN_TIMING_CASE5_SLOTS 0x2300UL
#define PN_TIMING_CASE5_CHARS 0x2022UL
#define PN_TIMING_CASE5_KNOWN 134217728

// 6: slots 2 and 2, the same offset: the OR 2 (NBG1's own page), the sum 4.
#define PN_TIMING_CASE6_NAME "OR/sum: A1 s2, B1 s2"
#define PN_TIMING_CASE6_A0 0xFF44FFFFUL
#define PN_TIMING_CASE6_A1 0xF0FFFFFFUL
#define PN_TIMING_CASE6_B0 0xFF55FFFFUL
#define PN_TIMING_CASE6_B1 0xF1FFFFFFUL
#define PN_TIMING_CASE6_ON 3
#define PN_TIMING_CASE6_SLOTS 0x2200UL
#define PN_TIMING_CASE6_CHARS 0x2022UL
#define PN_TIMING_CASE6_KNOWN 67108864

// 7: slots 1 and 5: the OR 5 (NBG1's own page), the sum 6.
#define PN_TIMING_CASE7_NAME "OR/sum: A1 s1, B1 s5"
#define PN_TIMING_CASE7_A0 0xFF44FFFFUL
#define PN_TIMING_CASE7_A1 0xF0FFFFFFUL
#define PN_TIMING_CASE7_B0 0xFF55FFFFUL
#define PN_TIMING_CASE7_B1 0xF1FFFFFFUL
#define PN_TIMING_CASE7_ON 3
#define PN_TIMING_CASE7_SLOTS 0x1500UL
#define PN_TIMING_CASE7_CHARS 0x2022UL
#define PN_TIMING_CASE7_KNOWN 536870912

// 8: slots 3 and 3: the OR 3, the sum 6.
#define PN_TIMING_CASE8_NAME "OR/sum: A1 s3, B1 s3"
#define PN_TIMING_CASE8_A0 0xFF44FFFFUL
#define PN_TIMING_CASE8_A1 0xF0FFFFFFUL
#define PN_TIMING_CASE8_B0 0xFF55FFFFUL
#define PN_TIMING_CASE8_B1 0xF1FFFFFFUL
#define PN_TIMING_CASE8_ON 3
#define PN_TIMING_CASE8_SLOTS 0x3300UL
#define PN_TIMING_CASE8_CHARS 0x2022UL
#define PN_TIMING_CASE8_KNOWN 134217728

// 9: control for 11 and 12: NBG1 alone, its pattern names at T1 of A1 (slot 3) and its characters at T2-T3 of
// B1, as a screen reading A1 for the A0/B0 pair would: (A1, 3).
#define PN_TIMING_CASE9_NAME "control: N1 alone A1 s3, CG B1"
#define PN_TIMING_CASE9_A0 0xFFFFFFFFUL
#define PN_TIMING_CASE9_A1 0xF1FFFFFFUL
#define PN_TIMING_CASE9_B0 0xFFFFFFFFUL
#define PN_TIMING_CASE9_B1 0xFF55FFFFUL
#define PN_TIMING_CASE9_ON 2
#define PN_TIMING_CASE9_SLOTS 0x0300UL
#define PN_TIMING_CASE9_CHARS 0x3333UL
#define PN_TIMING_CASE9_KNOWN 2048

// 10: control, the A0/B0 pair at different timings (648a's page 5): NBG0 at T3 of A0 (slot 1), NBG1 at T1 of
// B0 (slot 2), their characters at T2-T3 of A1 and B1: (A0, 1) and (B0, 2).
#define PN_TIMING_CASE10_NAME "control: N0 A0 T3, N1 B0 T1"
#define PN_TIMING_CASE10_A0 0xFFF0FFFFUL
#define PN_TIMING_CASE10_A1 0xFF44FFFFUL
#define PN_TIMING_CASE10_B0 0xF1FFFFFFUL
#define PN_TIMING_CASE10_B1 0xFF55FFFFUL
#define PN_TIMING_CASE10_ON 3
#define PN_TIMING_CASE10_SLOTS 0x1200UL
#define PN_TIMING_CASE10_CHARS 0x1333UL
#define PN_TIMING_CASE10_KNOWN 262146

// 11: 648b's page 10, the A0/B0 pair at T1: NBG0 at A0 (slot 1), NBG1 at B0 (slot 2). The OR and the sum are
// slot 3: (B0, 3) if NBG1 reads its own bank, (A1, 3) if the other pair's A bank.
#define PN_TIMING_CASE11_NAME "A0/B0 pair: A0 s1, B0 s2"
#define PN_TIMING_CASE11_A0 0xF0FFFFFFUL
#define PN_TIMING_CASE11_A1 0xFF44FFFFUL
#define PN_TIMING_CASE11_B0 0xF1FFFFFFUL
#define PN_TIMING_CASE11_B1 0xFF55FFFFUL
#define PN_TIMING_CASE11_ON 3
#define PN_TIMING_CASE11_SLOTS 0x1200UL
#define PN_TIMING_CASE11_CHARS 0x1333UL
#define PN_TIMING_CASE11_KNOWN 524288

// 12: the same pair, slots 1 and 3: the OR 3, the sum 4, in B0 or A1.
#define PN_TIMING_CASE12_NAME "A0/B0 pair: A0 s1, B0 s3"
#define PN_TIMING_CASE12_A0 0xF0FFFFFFUL
#define PN_TIMING_CASE12_A1 0xFF44FFFFUL
#define PN_TIMING_CASE12_B0 0xF1FFFFFFUL
#define PN_TIMING_CASE12_B1 0xFF55FFFFUL
#define PN_TIMING_CASE12_ON 3
#define PN_TIMING_CASE12_SLOTS 0x1300UL
#define PN_TIMING_CASE12_CHARS 0x1333UL
#define PN_TIMING_CASE12_KNOWN 524288

// 13: 648b's page 12, the adjacent timings the other way: NBG3 at T0 of A1 (slot 4), NBG2 at T1 of B1 (slot 5),
// their characters at T0-T1 of A0 and B0. Both draw their own pages if adjacent timings are apart, as 648b's
// page 11 (T1 against T0) drew: (A1, 4) and (B1, 5).
#define PN_TIMING_CASE13_NAME "adjacent: N3 A1 T0, N2 B1 T1"
#define PN_TIMING_CASE13_A0 0x77FFFFFFUL
#define PN_TIMING_CASE13_A1 0x3FFFFFFFUL
#define PN_TIMING_CASE13_B0 0x66FFFFFFUL
#define PN_TIMING_CASE13_B1 0xF2FFFFFFUL
#define PN_TIMING_CASE13_ON 12
#define PN_TIMING_CASE13_SLOTS 0x0054UL
#define PN_TIMING_CASE13_CHARS 0x2022UL
#define PN_TIMING_CASE13_KNOWN 536875008

#endif /* !PN_TIMING_H */
