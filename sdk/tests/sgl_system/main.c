/**
 *    Name:         main.c
 *    Description:  libsgl's base state against spec/sgl/system.md (#18, #255): the records' control program,
 *                  slInitSystem, 8 frames, then slSynch in a loop, with nothing called; sgl_system.py dumps the
 *                  chips at frame 1200 and compares them with system.md's state for the disc's mode.
 *    Version:      0.10.0
 *    Created:      28-11-2026
 *    Modified:     24-12-2026 (0.10.0: the smpc control, #486)
 *                  07-12-2026 (0.7.0: the marks around slInitSystem and the order control, #514)
 *                  09-12-2026 (0.7.1: the controls take Janus's cell set and base state, #584)
 *                  14-12-2026 (0.8.0: the tvmd control, #568)
 *                  14-12-2026 (0.9.0: slCheckIntBackSet's result and the intback control, #486, #561)
 *    Author:       Sebastian Toyos
 *
 *    SGL_SYSTEM_TV is the mode (CMakeLists.txt builds one disc per mode system.md measured). The modes other
 *    than TV_320x224 pass a table of 100 zeroed TEXTUREs, as system.md's runs m240tex, m256 and m704 do.
 *    SGL_SYSTEM_PRE stops the program at main, before slInitSystem: system.md's run pre224 (#269). SGL_SYSTEM_START
 *    reads SR and GBR at main's start and a thread-local variable, and leaves them in VDP2 VRAM for sgl_system.py
 *    (system.md, "What SGL's start does before main", #260; the block where GBR points, #269). SGL_SYSTEM_FILL fills
 *    VDP1's four command tables with a mark before slInitSystem, so sgl_system.py can tell the words slInitSystem
 *    writes from the ones it leaves (#319).
 *
 *    The controls, each of which sgl_system.py must fail: of libsgl's cells (#362), SGL_SYSTEM_CONTROL_TWICE puts a
 *    second copy of the block in the program and SGL_SYSTEM_CONTROL_EMPTY clears the region at 0x25E60040 after
 *    slInitSystem; of the command tables (#319), SGL_SYSTEM_CONTROL_WHOLE writes after slInitSystem every table
 *    word libsgl leaves, as a base state that wrote the tables whole would, and SGL_SYSTEM_CONTROL_WORD writes one
 *    word more than system.md says slInitSystem writes (#350): table 0's CMDXA, which libsgl wrote before that.
 *
 *    0.7.0 (#514): the program reads the SCU's version register right before slInitSystem and right after it, the
 *    marks system.md's runs read around the call, so sgl_system.py finds the call in the native's --events and checks
 *    the order of TV_704x480's clock change there. Its control, SGL_SYSTEM_CONTROL_ORDER, sends RESENAB between the
 *    first mark and slInitSystem: the order libsgl had before #514, its own RESENAB before the boot ROM's routine.
 *
 *    0.8.0 (#568): SGL_SYSTEM_CONTROL_TVMD writes TVMD 0000 between the first mark and slInitSystem, so the call's
 *    first VDP2 write isn't system.md's TVMD.
 *
 *    0.9.0 (#486, #561): after the second mark the program writes slCheckIntBackSet's result to the SCU's VER;
 *    SGL_SYSTEM_CONTROL_INTBACK calls slIntBackCancel before that mark, so no frame has an INTBACK.
 *
 *    0.10.0 (#486): SGL_SYSTEM_CONTROL_SMPC writes port 1's DDR1 at 01 between the first mark and slInitSystem, and
 *    INTBACK's break request (IREG0 40, ST-169-R1 p. 50) after each slSynch: SMPC writes system.md's lists don't have.
 */

#include <stdint.h>
#include <string.h>

#include <janus.h>

#include <sgl.h>

#ifndef SGL_SYSTEM_TV
#error "SGL_SYSTEM_TV is set by CMakeLists.txt: the mode of slInitSystem's first argument"
#endif

/* The runs' arguments (system.md): 100 textures, a frame count of 1, 8 frames before the loop. */
#define TEST_TEXTURES		100
#define TEST_FRAMES		1
#define TEST_WARM_UP		8
#define TEST_TV_320X224		0x0000

/* Four-aligned: SGL reads the table 32 bits at a time (system.md, "The texture table"). */
static TEXTURE _textures[TEST_TEXTURES] __aligned(4);

#ifdef SGL_SYSTEM_START
/* A thread-local variable with a value of its own, which the start copies into the master's block from the
 * template (picolibc's _init_tls): read where GBR points, it holds the value only if the block is there.
 * Volatile, so the compiler reads it and doesn't fold the initializer in. */
#define TEST_TLS_VALUE		0x1234ABCD
static __thread volatile uint32_t _tls_word = TEST_TLS_VALUE;

/* Where the probe leaves SR, GBR, the variable and its address: VDP2 VRAM's last 16 bytes, outside every region
 * slInitSystem writes, which it leaves zero (system.md, "VDP2 VRAM"); sgl_system.py reads them there. */
#define TEST_PROBE_ADDRESS	0x25E7FFF0
#endif

#ifdef SGL_SYSTEM_FILL
/* VDP1 VRAM's four command tables, 32 bytes each from its start (ST-013-R3 chapter 6), 64 words, each filled with
 * the mark and its own index, so a word left in place is told from one moved; sgl_system.py has the same three
 * values (FILL_*). No word SGL leaves in system.md (m224) has the mark's high byte. */
#define TEST_FILL_ADDRESS	0x25C00000
#define TEST_FILL_WORDS		64
#define TEST_FILL_MARK		0xA500
#endif

#ifdef SGL_SYSTEM_CONTROL_TWICE
/* Janus's cell set a second time (first-state-cells.inc, #584): an array of its bytes, kept by its address in a
 * volatile pointer, which the compiler can't fold away, so the disc holds the block twice. */
static const uint8_t _cells_again_block[] __aligned(4) = {
#include "first-state-cells.inc"
};

static const uint8_t * volatile _cells_again = _cells_again_block;
#endif

#ifdef SGL_SYSTEM_CONTROL_EMPTY
/* The second region system.md gives for SGL's cells (system.md, "VDP2 VRAM": 0x25E60040-0x25E625FF). */
#define TEST_CELLS_ADDRESS1	0x25E60040
#define TEST_CELLS_BYTES	9664
#endif

#ifdef SGL_SYSTEM_CONTROL_WHOLE
/* The mask of the words slInitSystem writes, Janus's base state's (first-state.h, bit w of a table's mask is its
 * word w, #584): the control writes the others, 0000, each table's 16th word (the dummy, bit 15 never set) among
 * them. */
#include <sys/first-state.h>

#define TEST_TABLE_ADDRESS	0x25C00000
#define TEST_TABLE_COUNT	4
#define TEST_TABLE_WORDS	16	/* 32 bytes a command table (ST-013-R3 chapter 6) */
#endif

/* The marks around slInitSystem (#514): a read of the SCU's version register (SCU User's Manual, the register map:
 * VER at 25FE00C8H; Janus's scu/map.h), which no code of Janus's or libsgl's reads, as system.md's runs mark the call. */
#define TEST_MARK()		((void)MEMORY_READ(32, SCU(VER)))

/* The value Janus's kept start wrote to TVMD before #568: everything 0, the display off in 320 by 224. */
#define SGL_SYSTEM_CONTROL_TVMD_VALUE	0x0000

#ifdef SGL_SYSTEM_CONTROL_WORD
/* Table 0's CMDXA: word 6 of the command table at VDP1 VRAM's start (ST-013-R3 chapter 6, +0C), which slInitSystem
 * doesn't write (system.md, "Which of those words SGL writes"); 0000 is what system.md's m224 lists there, the value
 * libsgl wrote before #350's answer. The frames don't write table 0, so the word stays. */
#define TEST_WORD_ADDRESS	0x25C0000C
#define TEST_WORD_VALUE		0x0000
#endif

int
main(void)
{
#ifdef SGL_SYSTEM_PRE
	/* system.md's run pre224: stopped before slInitSystem, every interrupt still masked as SGL's start leaves them
	 * (libsgl's start.c, #583), so its dump holds what the BIOS and libsgl's start left when main started (#269). */
	while (true) {
	}
#endif

#ifdef SGL_SYSTEM_START
	/* Before anything else: what SGL's start leaves (system.md: SR 000000F0, GBR 060FFC00 at main). */
	uint32_t sr;
	uint32_t gbr;

	__asm__ volatile ("stc sr, %0" : "=r" (sr));
	__asm__ volatile ("stc gbr, %0" : "=r" (gbr));
#endif

#ifdef SGL_SYSTEM_FILL
	volatile uint16_t * const fill = (volatile uint16_t *)TEST_FILL_ADDRESS;

	for (uint32_t k = 0; k < TEST_FILL_WORDS; k++) {
		fill[k] = (uint16_t)(TEST_FILL_MARK | k);
	}
#endif

	TEST_MARK();
#ifdef SGL_SYSTEM_CONTROL_ORDER
	smpc_smc_resenab_call();
#endif
#ifdef SGL_SYSTEM_CONTROL_TVMD
	/* #568's control: TVMD 0000 between the mark and slInitSystem, the first VDP2 write Janus's kept start made
	 * before #568 (vdp_init.c's _vdp2_kept_init). */
	MEMORY_WRITE(16, VDP2(TVMD), SGL_SYSTEM_CONTROL_TVMD_VALUE);
#endif
#ifdef SGL_SYSTEM_CONTROL_SMPC
	smpc_port_direction_set(1, 0x01);
#endif
	slInitSystem(SGL_SYSTEM_TV, (SGL_SYSTEM_TV == TEST_TV_320X224) ? NULL : _textures, TEST_FRAMES);
#ifdef SGL_SYSTEM_CONTROL_INTBACK
	/* #486's and #561's control: no INTBACK from the next frame on, and slCheckIntBackSet false. */
	(void)slIntBackCancel();
#endif
	TEST_MARK();
	/* slCheckIntBackSet's result where the native's events show it (#561): a write to the SCU's version register,
	 * which is read-only, right after the mark. */
	MEMORY_WRITE(32, SCU(VER), slCheckIntBackSet() ? 1 : 0);

#ifdef SGL_SYSTEM_CONTROL_TWICE
	(void)_cells_again;
#endif
#ifdef SGL_SYSTEM_CONTROL_EMPTY
	(void)memset((void *)TEST_CELLS_ADDRESS1, 0, TEST_CELLS_BYTES);
#endif
#ifdef SGL_SYSTEM_CONTROL_WORD
	*(volatile uint16_t *)TEST_WORD_ADDRESS = TEST_WORD_VALUE;
#endif
#ifdef SGL_SYSTEM_CONTROL_WHOLE
	volatile uint16_t * const words = (volatile uint16_t *)TEST_TABLE_ADDRESS;

	for (uint32_t t = 0; t < TEST_TABLE_COUNT; t++) {
		for (uint32_t w = 0; w < TEST_TABLE_WORDS; w++) {
			if ((first_state_base_vdp1_cmdt_masks[t] & (1U << w)) == 0) {
				words[t * TEST_TABLE_WORDS + w] = 0x0000;
			}
		}
	}
#endif

#ifdef SGL_SYSTEM_START
	/* After slInitSystem, which clears VDP2 VRAM. */
	volatile uint32_t * const probe = (volatile uint32_t *)TEST_PROBE_ADDRESS;

	probe[0] = sr;
	probe[1] = gbr;
	probe[2] = _tls_word;
	probe[3] = (uint32_t)(uintptr_t)&_tls_word;
#endif

	for (uint32_t i = 0; i < TEST_WARM_UP; i++) {
		slSynch();
#ifdef SGL_SYSTEM_CONTROL_SMPC
		MEMORY_WRITE(8, IREG(0), 0x40);
#endif
	}

	while (true) {
		slSynch();
	}

	return 0;
}
