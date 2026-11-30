/**
 *    Name:         main.c
 *    Description:  Janus's exception screen on the console (#348). The s9 disc of #16 ends in a CPU address error
 *                  and the console shows only the handler's green back screen, where the native shows the registers.
 *                  This disc takes the same address error on purpose and runs __exception_assert's steps itself,
 *                  with a mark the console can show without a serial link: a colour written straight into the back
 *                  screen's colour word after each step, and at the end a colour that says whether the font, its
 *                  palette and the page reached VRAM and colour RAM, read back after the commit. The lines, if NBG3
 *                  shows them, are the legend of the colours. Two seconds after the verdict the CPU writes one more
 *                  row into the page in VRAM, no DMA: a row that shows under a legend that doesn't says the page's
 *                  DMA is what the console lost; no row at all says NBG3 itself is not shown there.
 *    Version:      0.4.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 *
 *    Six discs (CMakeLists.txt): exception_screen_sgl, s9's state (slInitSystem, the frames, then the error, as
 *    sgl_events does) and the handler's steps as Janus runs them; exception_screen_sgl_wait2, the same with SCU DMA
 *    level 2 waited after the flush and before the commit, the one step Janus doesn't wait;
 *    exception_screen_sgl_noflush, the control: the same without the flush, so the page never leaves work RAM and
 *    the native too must end in the page's colour with no text (a probe that can't show the loss it looks for
 *    measures nothing, CLAUDE.md); exception_screen_janus, the handler's steps under Janus's own state, no SGL;
 *    exception_screen_sgl_sweep (0.3.0): after the verdict and the CPU's row, libsgl's registers undone one at a
 *    time, 3 s each under its own colour, in a loop; exception_screen_sgl_sweep2 (0.4.0): the register the first
 *    sweep named, the cycle patterns of the banks NBG3 doesn't use, bank by bank and timing by timing.
 *
 *    The console's reading of 30-11-2026 (the four 0.2.0 discs, Sebas's videos, #348): sgl and sgl_wait2 end bright
 *    green (font, palette, page rows 0 and 16 all in the chips) with nothing on NBG3, not the legend and not the
 *    CPU's row two seconds later; sgl_noflush ends blue (page missing, the control) with nothing either; janus
 *    ends bright green with the legend and the row, in yellow. So the loss is not the DMA, the font or the
 *    palette: under libsgl's base state, as __reset() and dbgio leave it, the console does not display NBG3, and
 *    under Janus's own state it does; the native displays it under both. The two final states differ only in the
 *    registers the handler never writes (#16's s9 dump against the janus disc's): RAMCTL 1327 (colour RAM mode 1,
 *    the rotation data banks A0 A1 B0) against 0301; CYCA0, CYCA1, CYCB0 FEEE EEEE against FFFF FFFF; CYCB1 0447
 *    55F3 against FFF7 FFF3; CHCTLA 1010 (NBG0 and NBG1 at 256 colours) against 0000; TVMD 8100 (BDCLMD) against
 *    8000; SPCTL 0023 against 0020; PRINA 0307 and PRIR 0004 against 0101 and 0001; windows 0 and 1 at (0,0)-
 *    (27E,1BE) against 0; NBG0 to NBG2 and RBG0's pattern name control and map registers set against 0. The first
 *    sweep tried each of those alone (the rotation data banks ST-058-R2 says count only while RBG0 shows, p. 147,
 *    and colour RAM mode 1 is what the 18 discs that show their pages on the console run under), then all
 *    together, from the handler's own state, which the shadow registers still hold and __vdp2_commit(0) puts back
 *    before each step. The console's reading of it (Sebas's video, 30-11-2026): the legend and the CPU's row show
 *    under CYCA0, CYCA1 and CYCB0 at FFFF FFFF alone, under BGON 001B (RBG0 back on, whose RDBSxx banks are those
 *    three and so ignore their cycle patterns, p. 31) and under all together; under none of the other nine. So the
 *    "CPU read/write" timings (T1 to T7) libsgl leaves in the three banks NBG3 doesn't use keep NBG3's own reads
 *    in B1 from showing once RBG0 is off. The second sweep says which banks and which timings: B0 alone or A0 and
 *    A1 alone back to no access; the CPU timings only at NBG3's T3 and T7, or everywhere but; every timing CPU;
 *    a screen read instead of CPU; CPU timings in B1 itself beside NBG3's.
 *
 *    The marks go into both back screen tables: Janus's (__reset() puts the back screen at VDP2 VRAM 0x1FFFE,
 *    kernel/reset-internal.c) and libsgl's base state's (0x3FFFE: BKTAU 0001, BKTAL FFFF in #16's s2 dump). Before
 *    the commit the TV shows the one BKTA names, under whatever screens are on (libsgl's state displays NBG0, NBG1
 *    and RBG0, BGON 001B in that dump: a mark may be hidden there; //? whether those screens are transparent at
 *    s9's point is not measured); after the commit, Janus's. The last colour is the one that counts: a bright one
 *    is a verdict, a dark one the step the handler stopped in.
 *
 *    The handler is this file's own, installed in the CPU address error vector after the system's init. Janus's
 *    stub saves the registers for __exception_assert and this one prints none: what the probe measures is the
 *    screen, not the registers. Its steps are __exception_assert's (scu/bus/cpu/cpu_init.c at c80a1d8), in its
 *    order, with the marks and the read-backs between them, and nothing waited between the flush and the commit
 *    but what Janus waits (a hold there would let the page's DMA end before the registers' and hide the race the
 *    issue suspects). The read-back is "the first words changed": the device writes the font and the page where
 *    VRAM held something else (power-on, or libsgl's state); //? a page that happened to hold the same words would
 *    read as missing, not seen in the native's runs. The page is read at its first row and at the legend's last:
 *    SCU DMA levels 1 and 2 count their bytes in 12 bits (SCU User's Manual Figure 3.4, p. 42, "a maximum of
 *    4 Kbytes") and the device's flush asks for 0x1000, which is 0 in those bits; the native takes 0 as the 4 KB
 *    (#198, docs/decisions.md), and a console that moved less would land the first row and not the last.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <janus.h>

#if PROBE_SGL
#include <sgl.h>
#endif

#ifndef PROBE_SGL
#error "PROBE_SGL is set by CMakeLists.txt: 1 under libsgl's state, 0 under Janus's"
#endif
#ifndef PROBE_WAIT2
#error "PROBE_WAIT2 is set by CMakeLists.txt: 1 waits SCU DMA level 2 after the flush"
#endif
#ifndef PROBE_FLUSH
#error "PROBE_FLUSH is set by CMakeLists.txt: 0 leaves the flush out (the control)"
#endif
#ifndef PROBE_SWEEP
#error "PROBE_SWEEP is set by CMakeLists.txt: 1 sweeps libsgl's registers after the verdict, 2 the cycle patterns"
#endif
#ifndef PROBE_NAME
#error "PROBE_NAME is set by CMakeLists.txt: the disc's name"
#endif

/* s9's address error (#16's verdict of 29-11-2026): a longword write at A5A5A5A9, the pattern's pointer plus 4.
 * The console takes a misaligned MOV's address error one instruction late (#162, docs/decisions.md): late, not
 * never. */
#define PROBE_ERROR_ADDRESS		0xA5A5A5A9UL
#define PROBE_ERROR_VALUE		0xA5A5A5A5UL

/* The records' control program sgl_events follows (spec/sgl/event.md, "How these were measured"): slInitSystem
 * (TV_320x224, NULL, 1), then 8 frames. The Janus disc runs the same 8 frames with vdp2_sync. */
#define PROBE_TV_320X224		0x0000
#define PROBE_FRAMES			1
#define PROBE_WARM_UP			8

/* The two back screen colour words (the file's header): Janus's and libsgl's base state's. */
#define PROBE_BACK_JANUS		VDP2_VRAM_ADDR(0, 0x01FFFE)
#define PROBE_BACK_SGL			VDP2_VRAM_ADDR(1, 0x01FFFE)

/* What dbgio's VDP2 device writes (kernel/dbgio/devices/vdp2.c, DEFAULT_NBGX_CPD, DEFAULT_NBGX_MAP_PLANE_A,
 * DEFAULT_NBGX_PAL): the font at bank 3's 0x1C000, the page at bank 3's 0x1E000, the palette 127 of colour RAM in
 * mode 0 (32 bytes a palette; mode 1 puts palette 127 at the same bytes, ST-058-R2 colour RAM modes 0 and 1). */
#define PROBE_FONT_VRAM			VDP2_VRAM_ADDR(3, 0x1C000)
#define PROBE_PAGE_VRAM			VDP2_VRAM_ADDR(3, 0x1E000)
#define PROBE_PAL_CRAM			VDP2_CRAM_MODE_0_OFFSET(0, 127, 0)
#define PROBE_PAL_NUMBER		127
#define PROBE_SNAPSHOT_WORDS	16

/* The page's rows: 64 cells of one word each (the device's 1-word pattern names, vdp2.c DEFAULT_NBGX_PND), 40 of
 * them on the TV in TV_320x224 (the console's columns, _cons_dimensions_calculate). */
#define PROBE_PAGE_ROW_WORDS	64
#define PROBE_PAGE_ROW_BYTES	(PROBE_PAGE_ROW_WORDS * sizeof(uint16_t))
#define PROBE_PAGE_ROW(row)		(PROBE_PAGE_VRAM + ((row) * PROBE_PAGE_ROW_BYTES))
#define PROBE_COLUMNS			40

/* The font's words read back are a glyph with dots: glyph 0 is blank and reads as zeros over power-on's zeros
 * (the first build said "font missing" on the native). A glyph is 32 bytes (vdp2.c, DEFAULT_NBGX_CHAR_SIZE),
 * one for each byte of the 1bpp font in order, so 'A' sits at 'A' times 32. */
#define PROBE_FONT_GLYPH_BYTES	0x20
#define PROBE_FONT_GLYPH		'A'
#define PROBE_FONT_PROBE_VRAM	(PROBE_FONT_VRAM + (PROBE_FONT_GLYPH * PROBE_FONT_GLYPH_BYTES))

/* The pattern name the device writes for a glyph, built as the chip reads it (ST-058-R2, 1-word pattern name
 * data, 12-bit character number: bits 15-12 the palette's low nibble, bits 11-0 the character number's low 12
 * bits; the number's bits 14-12 and the palette's 6-4 come from PNCN3, as the device commits them). The font's
 * first character is its VRAM offset over 32 bytes: #16's s9 dump has 'E' as FE45. */
#define PROBE_FONT_CHAR_NUMBER	((PROBE_FONT_VRAM - VDP2_VRAM_ADDR(0, 0)) / PROBE_FONT_GLYPH_BYTES)
#define PROBE_PND(glyph)		((uint16_t)(((PROBE_PAL_NUMBER & 0x0F) << 12) | \
	((PROBE_FONT_CHAR_NUMBER + (glyph)) & 0x0FFF)))

/* The CPU's row: written into the page in VRAM, by the CPU, two seconds after the verdict (120 V-blank-ins at
 * 60 Hz, polled: __reset() left the mask at 15), below the legend. */
#define PROBE_HOLD_VBLANKS		120
#define PROBE_CPU_ROW			22
#define PROBE_CPU_ROW_TEXT		"CPU ROW: WRITTEN WITHOUT DMA, 2 S LATER"

/* The SCU DMA levels __exception_assert's path uses: the sync device's flush on level 2 (devices/vdp2.inc) and
 * __vdp2_commit(0) (cpu_init.c). */
#define PROBE_FLUSH_DMA_LEVEL	2
#define PROBE_COMMIT_DMA_LEVEL	0

/* The marks, one colour after each step (RGB1555, intensities 0 to 31), then the verdict. The marks are dark, the
 * verdicts bright: a dark final colour is the step the handler stopped in. */
#define PROBE_COLOR_AFTER_RESET		RGB1555(1, 15, 0, 0)	/* dark red: __reset() returned */
#define PROBE_COLOR_AFTER_DEV		RGB1555(1, 0, 0, 15)	/* dark blue: dbgio's VDP2 device up */
#define PROBE_COLOR_AFTER_FONT		RGB1555(1, 15, 15, 0)	/* dark yellow: font loaded */
#define PROBE_COLOR_AFTER_TEXT		RGB1555(1, 15, 0, 15)	/* dark magenta: lines printed */
#define PROBE_COLOR_AFTER_FLUSH		RGB1555(1, 0, 15, 15)	/* dark cyan: flush started */
#define PROBE_COLOR_AFTER_WAIT2		RGB1555(1, 15, 15, 15)	/* grey: level 2 waited (the wait2 disc) */
#define PROBE_COLOR_AFTER_COMMIT	RGB1555(1, 0, 7, 0)		/* Janus's green (reset-internal.c): commit landed */
#define PROBE_COLOR_PAGE_MISSING	RGB1555(1, 0, 0, 31)	/* blue: the page's first row at VRAM 0x7E000 unchanged */
#define PROBE_COLOR_TAIL_MISSING	RGB1555(1, 31, 0, 31)	/* bright magenta: first row there, the legend's last not */
#define PROBE_COLOR_FONT_MISSING	RGB1555(1, 31, 0, 0)	/* red: the font's words at VRAM 0x7C000 unchanged */
#define PROBE_COLOR_PAL_MISSING		RGB1555(1, 31, 31, 0)	/* yellow: palette 127's words unchanged */
#define PROBE_COLOR_ALL_LANDED		RGB1555(1, 0, 31, 0)	/* bright green: all there; the lines say if NBG3 shows */
#define PROBE_COLOR_NO_ERROR		RGB1555(1, 31, 31, 31)	/* white: the write took no address error */

/* The sweeps: each step holds 3 s (180 V-blank-ins), the loop starts over at the handler's own state. The values
 * written are the janus disc's final ones (its dump, the file's header) or libsgl's (s9's dump), the register
 * offsets ST-058-R2's (vdp2/map.h). A cycle pattern half is four timings, T0 in the high nibble of the low
 * register and T4 in the high nibble of the high one (p. 39): E is CPU read/write, F no access, 0 NBG0's pattern
 * name read, 7 NBG3's character read, 3 NBG3's pattern name read. */
#define PROBE_SWEEP_HOLD_VBLANKS	180
#define PROBE_SWEEP_RAMCTL_NO_RDBS	0x1300	/* libsgl's RAMCTL 1327 with the rotation data banks off */
#define PROBE_SWEEP_RAMCTL_CRMD0	0x0327	/* libsgl's RAMCTL 1327 in colour RAM mode 0 */
#define PROBE_SWEEP_CYC_NONE		0xFFFF	/* no access in the four timings */
#define PROBE_SWEEP_CYC_SGL_L		0xFEEE	/* libsgl's T0 to T3 in A0, A1 and B0: no access, then CPU */
#define PROBE_SWEEP_CYC_SGL_U		0xEEEE	/* libsgl's T4 to T7 there: CPU */
#define PROBE_SWEEP_CYC_CPU_T3_L	0xFFFE	/* CPU at T3 only */
#define PROBE_SWEEP_CYC_CPU_T7_U	0xFFFE	/* CPU at T7 only */
#define PROBE_SWEEP_CYC_CPU_NOT_T3_L	0xEEEF	/* CPU at T0 to T2, no access at T3 */
#define PROBE_SWEEP_CYC_CPU_NOT_T7_U	0xEEEF	/* CPU at T4 to T6, no access at T7 */
#define PROBE_SWEEP_CYC_ALL_CPU		0xEEEE	/* CPU in the four timings */
#define PROBE_SWEEP_CYC_NBG0_PN		0x0000	/* NBG0's pattern name read in the four timings, a screen that is off */
#define PROBE_SWEEP_CYCB1L_NBG3		0xFFF7	/* B1's T0 to T3: NBG3's character read at T3 alone */
#define PROBE_SWEEP_CYCB1U_NBG3		0xFFF3	/* B1's T4 to T7: NBG3's pattern name read at T7 alone */
#define PROBE_SWEEP_CYCB1L_CPU_NBG3	0xFEE7	/* B1's T0 to T3: CPU at T1 and T2 beside NBG3's T3 */
#define PROBE_SWEEP_CHCTLA_16		0x0000	/* NBG0 and NBG1 at 16 colours, 1x1 cells, no bitmap */
#define PROBE_SWEEP_TVMD_DISP		0x8000	/* display on, black border, 320x224 non-interlace */
#define PROBE_SWEEP_SPCTL_JANUS		0x0020	/* sprite type 0, palette and RGB mixed */
#define PROBE_SWEEP_PRINA_JANUS		0x0101	/* NBG0 and NBG1 at priority 1 */
#define PROBE_SWEEP_PRIR_JANUS		0x0001	/* RBG0 at priority 1 */
#define PROBE_SWEEP_WINDOW_WORDS	8		/* WPSX0 to WPEY1: the two normal windows' corners */
#define PROBE_SWEEP_BGON_SGL		0x001B	/* libsgl's screens: NBG0, NBG1, NBG3, RBG0 */
#define PROBE_SWEEP_MAP_WORDS		8		/* MPABN0 to MPCDN3: the normal screens' map registers */
#define PROBE_SWEEP_CYC_WORDS_ABC	6		/* CYCA0L to CYCB0U: the three banks NBG3 doesn't use */
#define PROBE_SWEEP_CYC_WORDS_BANK	2		/* a bank's two registers */

/* Janus's internals the handler calls as __exception_assert does (kernel/internal.h, scu/bus/b/vdp/vdp-internal.h,
 * not in janus.h). */
extern void __reset(void);
extern void __vdp2_commit(scu_dma_level_t level);
extern void __vdp2_commit_wait(scu_dma_level_t level);

/* The lines on NBG3: Janus's first line, then the legend. 40 columns in TV_320x224. The last one is the page's tail
 * the verdict reads. */
static const char * const _legend[] = {
	"Exception occurred: CPU address error",
	"#348 probe " PROBE_NAME,
#if PROBE_SWEEP == 1
	"verdict: green all there, blue page 0,",
	" magenta last row, red font, yellow pal",
	"then 3 s each, one register change:",
	" red      RAMCTL RDBS off (1300)",
	" orange   RAMCTL CRAM mode 0 (0327)",
	" black    CYCA0 A1 B0 FFFF",
	" lime     CYCB1 FFF7 FFF3",
	" spring   CHCTLA 0000",
	" cyan     TVMD 8000",
	" azure    SPCTL 0020",
	" blue     PRINA 0101 PRIR 0001",
	" violet   windows W0 W1 0",
	" magenta  BGON 001B",
	" grey     NBG0-2 RBG0 pattern map 0",
	" rose     all of the above",
	" bright green  base again (loop)",
#elif PROBE_SWEEP == 2
	"3 s each, cycle patterns (base FEEE):",
	" red      B0 FFFF, A0 A1 FEEE",
	" orange   A0 A1 FFFF, B0 FEEE",
	" black    A0 FFFF alone",
	" lime     A1 FFFF alone",
	" spring   A0 A1 B0 CPU at T3 T7 only",
	" cyan     A0 A1 B0 CPU all but T3 T7",
	" azure    A0 A1 B0 all CPU (EEEE)",
	" blue     A0 A1 B0 NBG0 PN (0000)",
	" violet   A0 A1 B0 FFFF, B1 CPU T1 T2",
	" magenta  A0 A1 B0 FFFF, B1 NBG3 only",
	" grey     A0 A1 B0 FFFF (known good)",
	" bright green  base again (loop)",
#else
	"back colour after each step:",
	" dark red      __reset",
	" dark blue     dbgio VDP2 device",
	" dark yellow   font loaded",
	" dark magenta  lines printed",
	" dark cyan     flush started",
	" grey          level 2 waited",
	" green 7       commit landed",
	"verdict after the commit:",
	" blue          page row 0 missing",
	" magenta       page last row missing",
	" red           font missing in VRAM",
	" yellow        palette missing in CRAM",
	" bright green  all three there",
#endif
	"row 22, 2 s later: the CPU's, no DMA",
};

#define PROBE_LEGEND_ROWS		(sizeof(_legend) / sizeof(_legend[0]))
#define PROBE_TAIL_ROW			(PROBE_LEGEND_ROWS - 1)

_Static_assert(PROBE_CPU_ROW > PROBE_TAIL_ROW, "the CPU's row sits below the legend");
_Static_assert(sizeof(PROBE_CPU_ROW_TEXT) - 1 <= PROBE_COLUMNS, "the CPU's row fits the 40 columns");

static uint16_t _font_before[PROBE_SNAPSHOT_WORDS];
static uint16_t _pal_before[PROBE_SNAPSHOT_WORDS];
static uint16_t _page_before[PROBE_SNAPSHOT_WORDS];
static uint16_t _tail_before[PROBE_SNAPSHOT_WORDS];

/* The misaligned write as one MOV.L: the compiler, shown a constant odd address, splits a C longword store into four
 * MOV.B (the native took no error from the first build), and s9's error is libsgl's MOV.L. */
static inline void
_write_long(uintptr_t address, uint32_t value)
{
	__asm__ volatile ("mov.l %0, @%1" : : "r" (value), "r" (address) : "memory");
}

/* A mark: the colour word of both back screen tables, written by the CPU, no DMA and no register. */
static void
_mark(rgb1555_t color)
{
	MEMORY_WRITE(16, PROBE_BACK_JANUS, color.raw);
	MEMORY_WRITE(16, PROBE_BACK_SGL, color.raw);
}

static void
_snapshot(uint16_t *words, uintptr_t address)
{
	for (uint32_t i = 0; i < PROBE_SNAPSHOT_WORDS; i++) {
		words[i] = MEMORY_READ(16, address + (i * sizeof(uint16_t)));
	}
}

static bool
_changed(const uint16_t *words, uintptr_t address)
{
	for (uint32_t i = 0; i < PROBE_SNAPSHOT_WORDS; i++) {
		if (words[i] != MEMORY_READ(16, address + (i * sizeof(uint16_t)))) {
			return true;
		}
	}

	return false;
}

static void
_legend_puts(void)
{
	for (uint32_t i = 0; i < PROBE_LEGEND_ROWS; i++) {
		dbgio_puts(_legend[i]);
		dbgio_puts("\n");
	}
}

/* The CPU's row: the pattern names of the text, one word a cell, into the page in VRAM. */
static void
_cpu_row_write(void)
{
	const char * const text = PROBE_CPU_ROW_TEXT;
	const uintptr_t row = PROBE_PAGE_ROW(PROBE_CPU_ROW);

	for (uint32_t i = 0; text[i] != '\0'; i++) {
		MEMORY_WRITE(16, row + (i * sizeof(uint16_t)), PROBE_PND((uint8_t)text[i]));
	}
}

#if PROBE_SWEEP
/* A register written by the CPU, straight into the chip: the shadow keeps the handler's state for the next
 * restore. */
static void
_reg_write(uint32_t offset, uint16_t value)
{
	MEMORY_WRITE(16, VDP2(offset), value);
}

static void
_reg_fill(uint32_t offset, uint32_t words, uint16_t value)
{
	for (uint32_t i = 0; i < words; i++) {
		_reg_write(offset + (i * sizeof(uint16_t)), value);
	}
}

/* A bank's two cycle pattern registers. */
static void
_cyc_write(uint32_t offset_l, uint16_t low, uint16_t high)
{
	_reg_write(offset_l, low);
	_reg_write(offset_l + sizeof(uint16_t), high);
}
#endif

#if PROBE_SWEEP == 1
static void _step_rdbs_off(void)   { _reg_write(RAMCTL, PROBE_SWEEP_RAMCTL_NO_RDBS); }
static void _step_crmd0(void)      { _reg_write(RAMCTL, PROBE_SWEEP_RAMCTL_CRMD0); }
static void _step_cyc_abc(void)    { _reg_fill(CYCA0L, PROBE_SWEEP_CYC_WORDS_ABC, PROBE_SWEEP_CYC_NONE); }
static void _step_cycb1(void)      { _cyc_write(CYCB1L, PROBE_SWEEP_CYCB1L_NBG3, PROBE_SWEEP_CYCB1U_NBG3); }
static void _step_chctla(void)     { _reg_write(CHCTLA, PROBE_SWEEP_CHCTLA_16); }
static void _step_tvmd(void)       { _reg_write(TVMD, PROBE_SWEEP_TVMD_DISP); }
static void _step_spctl(void)      { _reg_write(SPCTL, PROBE_SWEEP_SPCTL_JANUS); }
static void _step_priorities(void) { _reg_write(PRINA, PROBE_SWEEP_PRINA_JANUS); _reg_write(PRIR, PROBE_SWEEP_PRIR_JANUS); }
static void _step_windows(void)    { _reg_fill(WPSX0, PROBE_SWEEP_WINDOW_WORDS, 0); }
static void _step_bgon_sgl(void)   { _reg_write(BGON, PROBE_SWEEP_BGON_SGL); }
static void
_step_maps(void)
{
	/* NBG0 to NBG2 and RBG0's pattern name control, the plane sizes and the normal screens' maps but NBG3's. */
	_reg_write(PNCN0, 0);
	_reg_write(PNCN1, 0);
	_reg_write(PNCN2, 0);
	_reg_write(PNCR, 0);
	_reg_write(PLSZ, 0);
	_reg_write(MPOFN, 0);
	_reg_fill(MPABN0, PROBE_SWEEP_MAP_WORDS - 2, 0);
}
static void
_step_all(void)
{
	_step_rdbs_off();
	_reg_write(RAMCTL, PROBE_SWEEP_RAMCTL_CRMD0 & PROBE_SWEEP_RAMCTL_NO_RDBS);
	_step_cyc_abc();
	_step_cycb1();
	_step_chctla();
	_step_tvmd();
	_step_spctl();
	_step_priorities();
	_step_windows();
	_step_maps();
}

static const struct {
	rgb1555_t color;
	const char *name;
	void (*apply)(void);
} _sweep[] = {
	{ RGB1555(1, 31, 0, 0),   "RAMCTL RDBS off",      _step_rdbs_off },
	{ RGB1555(1, 31, 15, 0),  "RAMCTL CRAM mode 0",   _step_crmd0 },
	{ RGB1555(1, 0, 0, 0),    "CYCA0 A1 B0 FFFF",     _step_cyc_abc },	/* black: the font is yellow */
	{ RGB1555(1, 15, 31, 0),  "CYCB1 FFF7 FFF3",      _step_cycb1 },
	{ RGB1555(1, 0, 31, 15),  "CHCTLA 0000",          _step_chctla },
	{ RGB1555(1, 0, 31, 31),  "TVMD 8000",            _step_tvmd },
	{ RGB1555(1, 0, 15, 31),  "SPCTL 0020",           _step_spctl },
	{ RGB1555(1, 0, 0, 31),   "PRINA 0101 PRIR 0001", _step_priorities },
	{ RGB1555(1, 15, 0, 31),  "windows 0",            _step_windows },
	{ RGB1555(1, 31, 0, 31),  "BGON 001B",            _step_bgon_sgl },
	{ RGB1555(1, 15, 15, 15), "NBG0-2 RBG0 maps 0",   _step_maps },
	{ RGB1555(1, 31, 0, 15),  "all of the above",     _step_all },
};
#elif PROBE_SWEEP == 2
/* From the handler's state (A0, A1, B0 at FEEE EEEE; B1 at 0447 55F3): which banks, which timings. */
static void _step_b0_none(void)    { _cyc_write(CYCB0L, PROBE_SWEEP_CYC_NONE, PROBE_SWEEP_CYC_NONE); }
static void _step_a_none(void)     { _cyc_write(CYCA0L, PROBE_SWEEP_CYC_NONE, PROBE_SWEEP_CYC_NONE); _cyc_write(CYCA1L, PROBE_SWEEP_CYC_NONE, PROBE_SWEEP_CYC_NONE); }
static void _step_a0_none(void)    { _cyc_write(CYCA0L, PROBE_SWEEP_CYC_NONE, PROBE_SWEEP_CYC_NONE); }
static void _step_a1_none(void)    { _cyc_write(CYCA1L, PROBE_SWEEP_CYC_NONE, PROBE_SWEEP_CYC_NONE); }
static void
_step_abc_cpu_t3_t7(void)
{
	_cyc_write(CYCA0L, PROBE_SWEEP_CYC_CPU_T3_L, PROBE_SWEEP_CYC_CPU_T7_U);
	_cyc_write(CYCA1L, PROBE_SWEEP_CYC_CPU_T3_L, PROBE_SWEEP_CYC_CPU_T7_U);
	_cyc_write(CYCB0L, PROBE_SWEEP_CYC_CPU_T3_L, PROBE_SWEEP_CYC_CPU_T7_U);
}
static void
_step_abc_cpu_not_t3_t7(void)
{
	_cyc_write(CYCA0L, PROBE_SWEEP_CYC_CPU_NOT_T3_L, PROBE_SWEEP_CYC_CPU_NOT_T7_U);
	_cyc_write(CYCA1L, PROBE_SWEEP_CYC_CPU_NOT_T3_L, PROBE_SWEEP_CYC_CPU_NOT_T7_U);
	_cyc_write(CYCB0L, PROBE_SWEEP_CYC_CPU_NOT_T3_L, PROBE_SWEEP_CYC_CPU_NOT_T7_U);
}
static void _step_abc_all_cpu(void) { _reg_fill(CYCA0L, PROBE_SWEEP_CYC_WORDS_ABC, PROBE_SWEEP_CYC_ALL_CPU); }
static void _step_abc_nbg0_pn(void) { _reg_fill(CYCA0L, PROBE_SWEEP_CYC_WORDS_ABC, PROBE_SWEEP_CYC_NBG0_PN); }
static void
_step_abc_none_b1_cpu(void)
{
	_reg_fill(CYCA0L, PROBE_SWEEP_CYC_WORDS_ABC, PROBE_SWEEP_CYC_NONE);
	_cyc_write(CYCB1L, PROBE_SWEEP_CYCB1L_CPU_NBG3, PROBE_SWEEP_CYCB1U_NBG3);
}
static void
_step_abc_none_b1_nbg3(void)
{
	_reg_fill(CYCA0L, PROBE_SWEEP_CYC_WORDS_ABC, PROBE_SWEEP_CYC_NONE);
	_cyc_write(CYCB1L, PROBE_SWEEP_CYCB1L_NBG3, PROBE_SWEEP_CYCB1U_NBG3);
}
static void _step_abc_none(void)   { _reg_fill(CYCA0L, PROBE_SWEEP_CYC_WORDS_ABC, PROBE_SWEEP_CYC_NONE); }

static const struct {
	rgb1555_t color;
	const char *name;
	void (*apply)(void);
} _sweep[] = {
	{ RGB1555(1, 31, 0, 0),   "B0 FFFF, A0 A1 FEEE",          _step_b0_none },
	{ RGB1555(1, 31, 15, 0),  "A0 A1 FFFF, B0 FEEE",          _step_a_none },
	{ RGB1555(1, 0, 0, 0),    "A0 FFFF alone",                _step_a0_none },	/* black: the font is yellow */
	{ RGB1555(1, 15, 31, 0),  "A1 FFFF alone",                _step_a1_none },
	{ RGB1555(1, 0, 31, 15),  "A0 A1 B0 CPU at T3 T7 only",   _step_abc_cpu_t3_t7 },
	{ RGB1555(1, 0, 31, 31),  "A0 A1 B0 CPU all but T3 T7",   _step_abc_cpu_not_t3_t7 },
	{ RGB1555(1, 0, 15, 31),  "A0 A1 B0 all CPU",             _step_abc_all_cpu },
	{ RGB1555(1, 0, 0, 31),   "A0 A1 B0 NBG0 PN",             _step_abc_nbg0_pn },
	{ RGB1555(1, 15, 0, 31),  "A0 A1 B0 FFFF, B1 CPU T1 T2",  _step_abc_none_b1_cpu },
	{ RGB1555(1, 31, 0, 31),  "A0 A1 B0 FFFF, B1 NBG3 only",  _step_abc_none_b1_nbg3 },
	{ RGB1555(1, 15, 15, 15), "A0 A1 B0 FFFF",                _step_abc_none },
};
#endif

#if PROBE_SWEEP
#define PROBE_SWEEP_STEPS		(sizeof(_sweep) / sizeof(_sweep[0]))

/* The sweep, forever: the handler's state again (bright green), then each step from it. */
static void
_sweep_run(void)
{
	while (true) {
		__vdp2_commit(PROBE_COMMIT_DMA_LEVEL);
		__vdp2_commit_wait(PROBE_COMMIT_DMA_LEVEL);
		_mark(PROBE_COLOR_ALL_LANDED);
		printf("#348 " PROBE_NAME " sweep base\n");
		vdp2_tvmd_vblank_in_next_wait(PROBE_SWEEP_HOLD_VBLANKS);

		for (uint32_t i = 0; i < PROBE_SWEEP_STEPS; i++) {
			__vdp2_commit(PROBE_COMMIT_DMA_LEVEL);
			__vdp2_commit_wait(PROBE_COMMIT_DMA_LEVEL);
			_sweep[i].apply();
			_mark(_sweep[i].color);
			printf("#348 " PROBE_NAME " sweep %lu %s\n", (unsigned long)(i + 1), _sweep[i].name);
			vdp2_tvmd_vblank_in_next_wait(PROBE_SWEEP_HOLD_VBLANKS);
		}
	}
}
#endif

/* __exception_assert's steps, marked. */
static void
_handler(void)
{
	__reset();
	_mark(PROBE_COLOR_AFTER_RESET);

	dbgio_init();
	dbgio_dev_deinit();
	dbgio_dev_default_init(DBGIO_DEV_VDP2);
	_mark(PROBE_COLOR_AFTER_DEV);

	_snapshot(_font_before, PROBE_FONT_PROBE_VRAM);
	_snapshot(_pal_before, PROBE_PAL_CRAM);
	vdp2_tvmd_vblank_in_next_wait(1);
	dbgio_dev_font_load();
	_mark(PROBE_COLOR_AFTER_FONT);

	dbgio_puts("\x1b[H\x1b[2J");
	_legend_puts();
	_mark(PROBE_COLOR_AFTER_TEXT);

	_snapshot(_page_before, PROBE_PAGE_ROW(0));
	_snapshot(_tail_before, PROBE_PAGE_ROW(PROBE_TAIL_ROW));
	vdp2_tvmd_vblank_in_next_wait(1);
#if PROBE_FLUSH
	dbgio_flush();
	_mark(PROBE_COLOR_AFTER_FLUSH);
#endif

#if PROBE_WAIT2
	scu_dma_level_wait(PROBE_FLUSH_DMA_LEVEL);
	_mark(PROBE_COLOR_AFTER_WAIT2);
#endif

	__vdp2_commit(PROBE_COMMIT_DMA_LEVEL);
	__vdp2_commit_wait(PROBE_COMMIT_DMA_LEVEL);
	_mark(PROBE_COLOR_AFTER_COMMIT);

	/* The verdict: what reached the chips, read back once level 2 is idle too. The SCI gets it for the native. */
	scu_dma_level_wait(PROBE_FLUSH_DMA_LEVEL);
	const bool font = _changed(_font_before, PROBE_FONT_PROBE_VRAM);
	const bool pal = _changed(_pal_before, PROBE_PAL_CRAM);
	const bool page = _changed(_page_before, PROBE_PAGE_ROW(0));
	const bool tail = _changed(_tail_before, PROBE_PAGE_ROW(PROBE_TAIL_ROW));
	printf("#348 " PROBE_NAME " font %s pal %s page %s tail %s\n", font ? "ok" : "missing", pal ? "ok" : "missing",
	    page ? "ok" : "missing", tail ? "ok" : "missing");

	if (!page) {
		_mark(PROBE_COLOR_PAGE_MISSING);
	} else if (!tail) {
		_mark(PROBE_COLOR_TAIL_MISSING);
	} else if (!font) {
		_mark(PROBE_COLOR_FONT_MISSING);
	} else if (!pal) {
		_mark(PROBE_COLOR_PAL_MISSING);
	} else {
		_mark(PROBE_COLOR_ALL_LANDED);
	}

	/* Two seconds with the verdict alone, then the CPU's row: the colour stays, the row is the second reading. */
	vdp2_tvmd_vblank_in_next_wait(PROBE_HOLD_VBLANKS);
	_cpu_row_write();
	printf("#348 " PROBE_NAME " cpu row written\n");

#if PROBE_SWEEP
	vdp2_tvmd_vblank_in_next_wait(PROBE_HOLD_VBLANKS);
	_sweep_run();
#endif

	/* abort() (libc/exit/abort.c): the mask and the loop, nothing else. */
	cpu_intc_mask_set(15);
	while (true) {
	}
}

int
main(void)
{
#if PROBE_SGL
	slInitSystem(PROBE_TV_320X224, NULL, PROBE_FRAMES);
	for (uint32_t i = 0; i < PROBE_WARM_UP; i++) {
		slSynch();
	}
#else
	/* Janus's state: TV_320x224, the back screen where __reset() keeps it, black, display on. */
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(PROBE_BACK_JANUS, RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
	for (uint32_t i = 0; i < PROBE_WARM_UP; i++) {
		vdp2_sync();
		vdp2_sync_wait();
	}
#endif

	/* After the system's init, so nothing of it puts the vector back. */
	cpu_intc_ihr_set(CPU_INTC_INTERRUPT_CPU_ADDRESS_ERROR, _handler);

	printf("#348 " PROBE_NAME " longword write at %08lX\n", (unsigned long)PROBE_ERROR_ADDRESS);
	_write_long(PROBE_ERROR_ADDRESS, PROBE_ERROR_VALUE);

	/* Not reached: the error is taken, late (#162). A console that gets here shows white. */
	printf("#348 " PROBE_NAME " no address error\n");
	_mark(PROBE_COLOR_NO_ERROR);
	while (true) {
	}

	return 0;
}
