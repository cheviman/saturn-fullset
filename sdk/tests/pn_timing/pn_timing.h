/**
 *    Name:         pn_timing.h
 *    Description:  #648's probe: the cases and the screen's layout, read by main.c and by pn_timing.py, which
 *                  parses these #define lines (an integer or a string each, no comment after the value): one
 *                  place for both.
 *
 *                  The question. ST-058-R2 p. 33 (Figure 3.3) reads pattern names from two banks at most in a
 *                  cycle, one of VRAM-A0 and B0 and one of A1 and B1. #342 measured on the US Model 2 that when
 *                  both banks of a pair hold pattern name reads, the A bank's are not made: both photos had them
 *                  at T0 in both banks. Whether the A bank still loses them when the two reads are at different
 *                  timings was never measured; the native applies the cut to that case too. The Japanese boot ROM
 *                  1.003's logo screen reads NBG3's pattern names at T2 of A1 and NBG2's at T0 of B1: the native
 *                  drops NBG3 (its metal background) and Mednafen draws it.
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
 *                  KNOWN is the console's answer where it is already known (the NBGs drawn, bit k NBGk), -1 where
 *                  it is the question: the same-timing control from #342's photos, the rule-kept control from
 *                  cc_ratio's (#169, every screen drawn).
 *    Version:      0.1.0
 *    Created:      10-12-2026
 *    Modified:     10-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef PN_TIMING_H
#define PN_TIMING_H

// The disc's name on every page, so a photo says which disc ran (two SAROO folders once ran the same disc).
#define PN_TIMING_DISC_ID "648a"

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
#define PN_TIMING_MARK_X 208
#define PN_TIMING_MARK_Y 4
#define PN_TIMING_MARK_SIDE 8
#define PN_TIMING_MARK_PITCH 11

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

// The NBGs on, bit k NBGk.
#define PN_TIMING_ON_ALL 15

#define PN_TIMING_CASES 9

// 1: the logo screen of 1.003 as the native dumps it at frame 1800 (#631): NBG3's pattern names at T2 of A1, NBG2's
// at T0 of B1, NBG3's characters at T0-T1 of A0 and NBG2's at T0-T1 of B0; NBG0's and NBG1's reads are in the
// registers (pattern names at T3 of A1 and T1 of B1), but only NBG2 and NBG3 are on.
#define PN_TIMING_CASE1_NAME "1.003's logo: N3 A1 T2, N2 B1 T0"
#define PN_TIMING_CASE1_A0 0x7744FFFFUL
#define PN_TIMING_CASE1_A1 0xFF30FFFFUL
#define PN_TIMING_CASE1_B0 0x6655FFFFUL
#define PN_TIMING_CASE1_B1 0x21FFFFFFUL
#define PN_TIMING_CASE1_ON 12
#define PN_TIMING_CASE1_KNOWN -1

// 2: the same registers with the four NBGs on, as the logo's flare frames show NBG0: A1 holds T2 and T3, B1 T0
// and T1.
#define PN_TIMING_CASE2_NAME "1.003's logo, four on"
#define PN_TIMING_CASE2_A0 0x7744FFFFUL
#define PN_TIMING_CASE2_A1 0xFF30FFFFUL
#define PN_TIMING_CASE2_B0 0x6655FFFFUL
#define PN_TIMING_CASE2_B1 0x21FFFFFFUL
#define PN_TIMING_CASE2_ON 15
#define PN_TIMING_CASE2_KNOWN -1

// 3: the reverse, A first: A1 at T0 and T1, B1 at T2 and T3; the characters as in 1.
#define PN_TIMING_CASE3_NAME "reverse: N3 A1 T0, N2 B1 T2"
#define PN_TIMING_CASE3_A0 0x7744FFFFUL
#define PN_TIMING_CASE3_A1 0x30FFFFFFUL
#define PN_TIMING_CASE3_B0 0x6655FFFFUL
#define PN_TIMING_CASE3_B1 0xFF21FFFFUL
#define PN_TIMING_CASE3_ON 15
#define PN_TIMING_CASE3_KNOWN -1

// 4: the control at the same timings, #342's case: A1 and B1 both at T0 (NBG3, NBG2) and T1 (NBG0, NBG1). The
// console lost the A bank's: NBG1 and NBG2 drawn.
#define PN_TIMING_CASE4_NAME "control, same timing: A1/B1 T0, T1"
#define PN_TIMING_CASE4_A0 0x7744FFFFUL
#define PN_TIMING_CASE4_A1 0x30FFFFFFUL
#define PN_TIMING_CASE4_B0 0x6655FFFFUL
#define PN_TIMING_CASE4_B1 0x21FFFFFFUL
#define PN_TIMING_CASE4_ON 15
#define PN_TIMING_CASE4_KNOWN 6

// 5: case 2 moved to the A0/B0 pair: pattern names in A0 (T2 NBG3, T3 NBG0) and B0 (T0 NBG2, T1 NBG1), the
// characters in A1 and B1.
#define PN_TIMING_CASE5_NAME "pair A0/B0: N3 A0 T2, N2 B0 T0"
#define PN_TIMING_CASE5_A0 0xFF30FFFFUL
#define PN_TIMING_CASE5_A1 0x7744FFFFUL
#define PN_TIMING_CASE5_B0 0x21FFFFFFUL
#define PN_TIMING_CASE5_B1 0x6655FFFFUL
#define PN_TIMING_CASE5_ON 15
#define PN_TIMING_CASE5_KNOWN -1

// 6: the control that keeps the rule: case 2's timings with NBG2's and NBG1's pattern names in B0 and their
// characters in B1, so the pairs hold A1 alone and B0 alone. Every screen is drawn, as cc_ratio's on the console.
#define PN_TIMING_CASE6_NAME "control, rule kept: A1 + B0"
#define PN_TIMING_CASE6_A0 0x7744FFFFUL
#define PN_TIMING_CASE6_A1 0xFF30FFFFUL
#define PN_TIMING_CASE6_B0 0x21FFFFFFUL
#define PN_TIMING_CASE6_B1 0x6655FFFFUL
#define PN_TIMING_CASE6_ON 15
#define PN_TIMING_CASE6_KNOWN 15

// 7: case 1 with only the two screens' reads in the registers: NBG0's and NBG1's (off in 1) taken out, to tell
// whether a pattern name read of a screen that is off counts.
#define PN_TIMING_CASE7_NAME "1.003's logo, only N2 and N3 reads"
#define PN_TIMING_CASE7_A0 0x77FFFFFFUL
#define PN_TIMING_CASE7_A1 0xFF3FFFFFUL
#define PN_TIMING_CASE7_B0 0x66FFFFFFUL
#define PN_TIMING_CASE7_B1 0x2FFFFFFFUL
#define PN_TIMING_CASE7_ON 12
#define PN_TIMING_CASE7_KNOWN -1

// 8: the nearest different timings: A1 at T1, B1 at T0.
#define PN_TIMING_CASE8_NAME "adjacent: N3 A1 T1, N2 B1 T0"
#define PN_TIMING_CASE8_A0 0x77FFFFFFUL
#define PN_TIMING_CASE8_A1 0xF3FFFFFFUL
#define PN_TIMING_CASE8_B0 0x66FFFFFFUL
#define PN_TIMING_CASE8_B1 0x2FFFFFFFUL
#define PN_TIMING_CASE8_ON 12
#define PN_TIMING_CASE8_KNOWN -1

// 9: far apart: A1 at T4, B1 at T0 (NBG3's characters at T0-T1, in Table 3.4's range of T4).
#define PN_TIMING_CASE9_NAME "far: N3 A1 T4, N2 B1 T0"
#define PN_TIMING_CASE9_A0 0x77FFFFFFUL
#define PN_TIMING_CASE9_A1 0xFFFF3FFFUL
#define PN_TIMING_CASE9_B0 0x66FFFFFFUL
#define PN_TIMING_CASE9_B1 0x2FFFFFFFUL
#define PN_TIMING_CASE9_ON 12
#define PN_TIMING_CASE9_KNOWN -1

#endif /* !PN_TIMING_H */
