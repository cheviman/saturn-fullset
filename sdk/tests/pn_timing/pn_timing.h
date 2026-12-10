/**
 *    Name:         pn_timing.h
 *    Description:  #648's probe: the cases and the screen's layout, read by main.c and by pn_timing.py, which
 *                  parses these #define lines (an integer or a string each, no comment after the value): one
 *                  place for both.
 *
 *                  The question. ST-058-R2 p. 33 (Figure 3.3) reads pattern names from two banks at most in a
 *                  cycle, one of VRAM-A0 and B0 and one of A1 and B1. #342 measured on the US Model 2 that when
 *                  both banks of a pair hold pattern name reads at T0, the A bank's are not made and the B bank's
 *                  are. The first disc (648a, 0.1.0, photos of 10-12-2026, docs/decisions.md) answered #648's
 *                  question: at different timings of a pair every read is made (1.003's logo, the reverse, the
 *                  A0/B0 pair, T4 against T0). But its control, A1 and B1 both at T0 (NBG3, NBG2) and both at T1
 *                  (NBG0, NBG1), drew NBG2 alone: the A bank's NBG3 and NBG0 lost, as #342, and the B bank's NBG1
 *                  too, which #342's rule keeps. This disc (648b) asks why: a same-timing pair alone at T0, T1, T2
 *                  and T3, with the same screens and with others, the sides swapped, the other pair, two pairs at
 *                  T0 and T2, and the adjacent timings the first disc's page 8 had and no photo shows. Colour RAM
 *                  entries no character uses are grey (PN_TIMING_UNUSED): a screen drawing dots it shouldn't shows
 *                  grey over the black back screen, so a screen covering another with them can be told from one
 *                  that draws nothing.
 *
 *                  Each case is a page of the disc, PN_TIMING_PAGE_FRAMES frames long, in turn: the four VRAM
 *                  cycle pattern registers' words (CYCxxL in the upper half, CYCxxU in the lower, T0 in the top
 *                  nibble, Table 3.5 p. 40: 0-3 NBGk's pattern names, 4-7 NBGk's characters, F no access) and the
 *                  NBGs on (bit k NBGk). VRAM is divided in four banks (RAMCTL 0300H, as the logo's) and every NBG
 *                  is a cell screen of 256 colours, 1 x 1 cells and 2-word pattern names (the logo's four), so it
 *                  needs one pattern name read and two character reads (Tables 3.2 and 3.3, pp. 33-34), the
 *                  character reads in Table 3.4's range (p. 34) of the pattern name read. The program puts each
 *                  NBG's page in the bank of its pattern name read and its characters in the bank of its
 *                  character reads, so p. 33 is the only rule a case breaks.
 *
 *                  The answer (photos of 10-12-2026, docs/decisions.md): at a same-timing pair the A bank's screen
 *                  draws none of its page and the B bank's draws the page at the OR of the two pages' offsets, in
 *                  its bank: NBG0's 4000H with NBG1's 8000H is C000H, NBG2's page, whose block is in column 2;
 *                  NBG3's 10000H with NBG2's C000H is 1C000H, which the program never writes (grey stripes).
 *
 *                  KNOWN is the console's answer where it is known: the columns whose block was drawn, bit k
 *                  column k, where NBG k's page has its block (the NBG drawing it is another at a same-timing
 *                  pair). Page 1's is its first pass, the one the emulator's frame shows: lines of the character
 *                  at VRAM address 0 and no block (Sebas, 10-12-2026, no photo); its photo, on the second pass,
 *                  has block 2, the page case 13 left at C000H of B1. -1 on page 12, not photographed.
 *    Version:      0.2.2
 *    Created:      10-12-2026
 *    Modified:     10-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef PN_TIMING_H
#define PN_TIMING_H

// The disc's name on every page, so a photo says which disc ran (two SAROO folders once ran the same disc).
#define PN_TIMING_DISC_ID "648b"

// The display: 320 x 224 (VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224), non-interlaced, so 8 timings a cycle
// (T0-T7, p. 31).
#define PN_TIMING_WIDTH 320
#define PN_TIMING_HEIGHT 224

// A page a case: 8 s at 60 Hz, then the next case; after the last, the first again.
#define PN_TIMING_PAGE_FRAMES 480

// The frames pn_timing.py reads on the native, one in the middle of each page: an SDK disc's program starts near
// frame 664 (BIOS 1.00a), and its first page then lasts PN_TIMING_PAGE_FRAMES.
#define PN_TIMING_FRAMES_FIRST 900
#define PN_TIMING_FRAMES_STEP 480

// NBGk's block: a checker of its two colours, cell by cell, in column k. Every x and y a multiple of 8, the cell
// side, and the screens are not scrolled, so a block is whole cells of its page.
#define PN_TIMING_BLOCK_LEFT 16
#define PN_TIMING_BLOCK_PITCH 80
#define PN_TIMING_BLOCK_W 56
#define PN_TIMING_BLOCK_Y 72
#define PN_TIMING_BLOCK_H 88

// The text, drawn by the VDP1 (its frame buffer is not in VDP2 VRAM, so no cycle pattern touches it): four lines
// at the top (the disc, the case, A0 and A1's words, B0 and B1's), three under each block (the NBG, its pattern
// name read, its character reads), LINE_H apart.
#define PN_TIMING_TEXT_X 8
#define PN_TIMING_TEXT_Y 0
// The labels start LABEL_X left of the block's column, every BLOCK_PITCH: the widest, "CG A0 T0,1", is about 72
// dots, so column 3's ends inside the screen.
#define PN_TIMING_LABEL_X 6
#define PN_TIMING_LABEL_Y 164
#define PN_TIMING_LINE_H 16

// The case marker, also by the VDP1: case + 1 white squares from MARK_X, MARK_PITCH apart, for pn_timing.py.
// Thirteen squares end at 192 + 12 x 9 + 7 = 307, inside the 320 dots.
#define PN_TIMING_MARK_X 192
#define PN_TIMING_MARK_Y 4
#define PN_TIMING_MARK_SIDE 7
#define PN_TIMING_MARK_PITCH 9

// The colours, 5 bits a channel (colour RAM mode 0, RGB 5 bits each, 3.4 p. 42): NBGk's hue says which channels
// it lights (4 red, 2 green, 1 blue), BRIGHT or DARK in the checker; the channels it doesn't light are LOW.
// NBG0 red, NBG1 green, NBG2 cyan, NBG3 yellow. ZERO is the dots of the character at VRAM address 0, the one a
// pattern name of 0 points to: a screen whose pattern names read as 0 (#342's photos of 29-11-2026) draws a
// magenta line every 8 lines over the whole screen.
#define PN_TIMING_BRIGHT 31
#define PN_TIMING_DARK 16
#define PN_TIMING_LOW 4
#define PN_TIMING_HUE_NBG0 4
#define PN_TIMING_HUE_NBG1 2
#define PN_TIMING_HUE_NBG2 3
#define PN_TIMING_HUE_NBG3 6
#define PN_TIMING_HUE_ZERO 5
// Every colour RAM entry no character's dots use: grey, all three channels at this level.
#define PN_TIMING_UNUSED 12

// The NBGs on, bit k NBGk.
#define PN_TIMING_ON_ALL 15

#define PN_TIMING_CASES 13

// 1: the first disc's T1 pair (page 4) alone: NBG0's pattern names at T1 of A1, NBG1's at T1 of B1,
// their characters at T2-T3 of A0 and B0. Does a pair at T1 lose both screens?
#define PN_TIMING_CASE1_NAME "T1 pair: N0 A1, N1 B1"
#define PN_TIMING_CASE1_A0 0xFF44FFFFUL
#define PN_TIMING_CASE1_A1 0xF0FFFFFFUL
#define PN_TIMING_CASE1_B0 0xFF55FFFFUL
#define PN_TIMING_CASE1_B1 0xF1FFFFFFUL
#define PN_TIMING_CASE1_ON 3
#define PN_TIMING_CASE1_KNOWN 0

// 2: the same pair at T1 with page 4's T0 screens: NBG3 at T1 of A1, NBG2 at T1 of B1. With 1, it
// tells the timing from the screens.
#define PN_TIMING_CASE2_NAME "T1 pair: N3 A1, N2 B1"
#define PN_TIMING_CASE2_A0 0xFF77FFFFUL
#define PN_TIMING_CASE2_A1 0xF3FFFFFFUL
#define PN_TIMING_CASE2_B0 0xFF66FFFFUL
#define PN_TIMING_CASE2_B1 0xF2FFFFFFUL
#define PN_TIMING_CASE2_ON 12
#define PN_TIMING_CASE2_KNOWN 0

// 3: page 4's T1 screens at T0: NBG0 at T0 of A1, NBG1 at T0 of B1, their characters at T0-T1.
#define PN_TIMING_CASE3_NAME "T0 pair: N0 A1, N1 B1"
#define PN_TIMING_CASE3_A0 0x44FFFFFFUL
#define PN_TIMING_CASE3_A1 0x0FFFFFFFUL
#define PN_TIMING_CASE3_B0 0x55FFFFFFUL
#define PN_TIMING_CASE3_B1 0x1FFFFFFFUL
#define PN_TIMING_CASE3_ON 3
#define PN_TIMING_CASE3_KNOWN 4

// 4: page 4's T0 pair alone: NBG3 at T0 of A1, NBG2 at T0 of B1. #342's rule: NBG2 drawn.
#define PN_TIMING_CASE4_NAME "T0 pair: N3 A1, N2 B1"
#define PN_TIMING_CASE4_A0 0x77FFFFFFUL
#define PN_TIMING_CASE4_A1 0x3FFFFFFFUL
#define PN_TIMING_CASE4_B0 0x66FFFFFFUL
#define PN_TIMING_CASE4_B1 0x2FFFFFFFUL
#define PN_TIMING_CASE4_ON 12
#define PN_TIMING_CASE4_KNOWN 0

// 5: a pair at T2: NBG3 at T2 of A1, NBG2 at T2 of B1, their characters at T0-T1 (Table 3.4's range
// of T2).
#define PN_TIMING_CASE5_NAME "T2 pair: N3 A1, N2 B1"
#define PN_TIMING_CASE5_A0 0x77FFFFFFUL
#define PN_TIMING_CASE5_A1 0xFF3FFFFFUL
#define PN_TIMING_CASE5_B0 0x66FFFFFFUL
#define PN_TIMING_CASE5_B1 0xFF2FFFFFUL
#define PN_TIMING_CASE5_ON 12
#define PN_TIMING_CASE5_KNOWN 0

// 6: a pair at T3: NBG3 at T3 of A1, NBG2 at T3 of B1, their characters at T0-T1 (in the range of T3).
#define PN_TIMING_CASE6_NAME "T3 pair: N3 A1, N2 B1"
#define PN_TIMING_CASE6_A0 0x77FFFFFFUL
#define PN_TIMING_CASE6_A1 0xFFF3FFFFUL
#define PN_TIMING_CASE6_B0 0x66FFFFFFUL
#define PN_TIMING_CASE6_B1 0xFFF2FFFFUL
#define PN_TIMING_CASE6_ON 12
#define PN_TIMING_CASE6_KNOWN 0

// 7: the first disc's page 4 again, its photo the answer: NBG2 alone.
#define PN_TIMING_CASE7_NAME "control, 648a's 4: T0, T1 pairs"
#define PN_TIMING_CASE7_A0 0x7744FFFFUL
#define PN_TIMING_CASE7_A1 0x30FFFFFFUL
#define PN_TIMING_CASE7_B0 0x6655FFFFUL
#define PN_TIMING_CASE7_B1 0x21FFFFFFUL
#define PN_TIMING_CASE7_ON 15
#define PN_TIMING_CASE7_KNOWN 4

// 8: two pairs in A1/B1 with a timing between them: NBG3 and NBG2 at T0, NBG0 and NBG1 at T2 (their
// characters at T2-T3, in the range of T2). Against 7, is it the second pair or T1?
#define PN_TIMING_CASE8_NAME "T0 and T2 pairs, the four on"
#define PN_TIMING_CASE8_A0 0x7744FFFFUL
#define PN_TIMING_CASE8_A1 0x3F0FFFFFUL
#define PN_TIMING_CASE8_B0 0x6655FFFFUL
#define PN_TIMING_CASE8_B1 0x2F1FFFFFUL
#define PN_TIMING_CASE8_ON 15
#define PN_TIMING_CASE8_KNOWN 4

// 9: 1 with the sides swapped: NBG1 at T1 of A1, NBG0 at T1 of B1, NBG1's characters in A0 and
// NBG0's in B0.
#define PN_TIMING_CASE9_NAME "T1 pair swapped: N1 A1, N0 B1"
#define PN_TIMING_CASE9_A0 0xFF55FFFFUL
#define PN_TIMING_CASE9_A1 0xF1FFFFFFUL
#define PN_TIMING_CASE9_B0 0xFF44FFFFUL
#define PN_TIMING_CASE9_B1 0xF0FFFFFFUL
#define PN_TIMING_CASE9_ON 3
#define PN_TIMING_CASE9_KNOWN 4

// 10: 1 in the other pair: NBG0 at T1 of A0, NBG1 at T1 of B0, the characters in A1 and B1.
#define PN_TIMING_CASE10_NAME "T1 pair in A0/B0: N0 A0, N1 B0"
#define PN_TIMING_CASE10_A0 0xF0FFFFFFUL
#define PN_TIMING_CASE10_A1 0xFF44FFFFUL
#define PN_TIMING_CASE10_B0 0xF1FFFFFFUL
#define PN_TIMING_CASE10_B1 0xFF55FFFFUL
#define PN_TIMING_CASE10_ON 3
#define PN_TIMING_CASE10_KNOWN 0

// 11: the first disc's page 8, not photographed: NBG3 at T1 of A1, NBG2 at T0 of B1.
#define PN_TIMING_CASE11_NAME "adjacent: N3 A1 T1, N2 B1 T0"
#define PN_TIMING_CASE11_A0 0x77FFFFFFUL
#define PN_TIMING_CASE11_A1 0xF3FFFFFFUL
#define PN_TIMING_CASE11_B0 0x66FFFFFFUL
#define PN_TIMING_CASE11_B1 0x2FFFFFFFUL
#define PN_TIMING_CASE11_ON 12
#define PN_TIMING_CASE11_KNOWN 12

// 12: the other way: NBG3 at T0 of A1, NBG2 at T1 of B1 (its characters at T0-T1, in the range of
// T1).
#define PN_TIMING_CASE12_NAME "adjacent: N3 A1 T0, N2 B1 T1"
#define PN_TIMING_CASE12_A0 0x77FFFFFFUL
#define PN_TIMING_CASE12_A1 0x3FFFFFFFUL
#define PN_TIMING_CASE12_B0 0x66FFFFFFUL
#define PN_TIMING_CASE12_B1 0xF2FFFFFFUL
#define PN_TIMING_CASE12_ON 12
#define PN_TIMING_CASE12_KNOWN -1

// 13: the first disc's page 2 again, its photo the answer: the four drawn.
#define PN_TIMING_CASE13_NAME "control, 1.003's logo, four on"
#define PN_TIMING_CASE13_A0 0x7744FFFFUL
#define PN_TIMING_CASE13_A1 0xFF30FFFFUL
#define PN_TIMING_CASE13_B0 0x6655FFFFUL
#define PN_TIMING_CASE13_B1 0x21FFFFFFUL
#define PN_TIMING_CASE13_ON 15
#define PN_TIMING_CASE13_KNOWN 15

#endif /* !PN_TIMING_H */
