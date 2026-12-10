/**
 *    Name:         first-state.h
 *    Description:  A system's first state as the program describes it (#584): an ordered list of steps (the clock,
 *                  VDP2 VRAM cleared, bytes and words copied, the VDP2 register shadow, the TV mode with its
 *                  resolution, the shadow written to the VDP2, the VDP1's command tables and registers, a program's
 *                  own function), run in the order given; and the data any program can take for it: a base state
 *                  and a cell set
 *    Version:      0.1.0
 *    Created:      09-12-2026
 *    Modified:     09-12-2026
 *    Author:       Sebastian Toyos
 *
 *    first_state_set runs the steps one after another, each as its kind says below, and nothing else: no step of
 *    its own, no clear, no wait. What a step writes it writes during the call, by the CPU, in the order the step
 *    gives, so the program decides what the chips see and when. A program on Janus calls it after __sys_init, with
 *    the chips started; a program whose own start runs instead of __sys_init (libsgl's, #269) can run a first part
 *    before its chips start, the clock change among it, and the rest after.
 *
 *    The base state (first-state-base.inc, gen_first_state_base.py) and the cell set (first-state-cells.inc,
 *    gen_first_state_cells.py) are data, not steps: a program puts them in its own steps, where it wants them.
 */

#ifndef _JANUS_KERNEL_SYS_FIRST_STATE_H_
#define _JANUS_KERNEL_SYS_FIRST_STATE_H_

#include <sys/cdefs.h>

#include <stdbool.h>
#include <stdint.h>

#include <sys/callback-list.h>

#include <vdp2/tvmd.h>

__BEGIN_DECLS

/* A command table's words that a step writes: CMDCTRL to CMDGRDA, the first 15 of its 16; the 16th is the table's
 * dummy word, which no command reads (ST-013-R3 5.4 Command Tables, p. 66, and chapter 6, p. 69). */
#define FIRST_STATE_VDP1_CMDT_WORDS     15

/* VDP2's registers, 180000H to 18011EH: 144 words, the register shadow's (ST-058-R2 16.1, p. 296-314; vdp2/map.h's
 * vdp2_ioregs_t). */
#define FIRST_STATE_VDP2_REG_COUNT      144

/* What a step does. */
typedef enum first_state_kind {
	/* The system clock a horizontal resolution runs on, changed through the boot ROM's routine if the clock isn't
	 * that one already: the 320 mode's (26.8741 MHz on NTSC) for 320 and 640 dots, the 352 mode's (28.6364 MHz) for
	 * 352 and 704 (SMPC User's Manual ST-169-R1, 1.1 and Table 1.1, p. 3). Applications are forbidden from issuing
	 * this command directly and must instead invoke the SATURN boot ROM's clock-change routine (CKCHG352 p. 30,
	 * CKCHG320 p. 31): the routine leaves the slave SH-2 off and the VDP1, VDP2, SCU and SCSP at their power-on
	 * values, so the step starts the slave again (as cpu_dual had it, vdp2_tvmd_display_res_set's way) only when
	 * asked: a program whose chips start after the step leaves it off. */
	FIRST_STATE_CLOCK,
	/* VDP2 VRAM's 512 KB cleared, 25E00000H to 25E7FFFFH (ST-058-R2 3.1, Address Map), by the C library's memset. */
	FIRST_STATE_VDP2_VRAM_CLEAR,
	/* Bytes copied to bus addresses, a list of blocks in order, each by the C library's memcpy: VDP2 VRAM takes the
	 * CPU's byte, word and longword writes (ST-058-R2 1.2, p. 3). //? Color RAM's byte writes are not stated in
	 * ST-058-R2: a block there is word-aligned and a whole number of words, as the base state's. */
	FIRST_STATE_BYTES,
	/* 16-bit words written to a bus address one after another, a write each: VDP1 VRAM and its tables (ST-013-R3
	 * 2.1, VRAM, p. 19). */
	FIRST_STATE_WORDS,
	/* The whole register shadow from 144 words, 180000H to 18011EH in order. */
	FIRST_STATE_VDP2_REGS,
	/* Register words of the shadow: each a register's offset from 180000H (vdp2/map.h's names) and its value. */
	FIRST_STATE_VDP2_REG_WORDS,
	/* TVMD's LSMD, VRESO and HRESO in the shadow (ST-058-R2 TVMD, p. 17), DISP and BDCLMD left as the shadow has
	 * them, and the display's size kept for vdp2_tvmd_display_res_get: the width HRESO gives (320, 352, 640, 704
	 * dots; 480 lines in the exclusive monitor modes), the height VRESO gives (224, 240 or 256 lines), twice that in
	 * double-density interlace (LSMD 11). Nothing is written to the VDP2 and the clock isn't changed: that is
	 * FIRST_STATE_VDP2_REGS_WRITE's and FIRST_STATE_CLOCK's. //? 256 lines on an NTSC console are not measured
	 * (vdp2_tvmd_display_res_set refuses them, #37): the step writes what the program describes. */
	FIRST_STATE_TV_MODE,
	/* The shadow to the VDP2's registers now: 144 writes of a word, 180000H to 18011EH in order, each the word the
	 * shadow holds, the read-only TVSTAT, HCNT and VCNT among them (ST-058-R2 16.1: writes there change nothing). */
	FIRST_STATE_VDP2_REGS_WRITE,
	/* Command tables' words in VDP1 VRAM from its start, 32 bytes a table (ST-013-R3 5.4, p. 66): of each table,
	 * the words whose bit is set in its mask (bit w for word w, CMDCTRL's bit 0 to CMDGRDA's bit 14), in order; the
	 * others keep what VDP1 VRAM holds. */
	FIRST_STATE_VDP1_CMDT,
	/* The coordinates that follow the display's size, written to three command tables in VDP1 VRAM: the system
	 * clipping table's CMDXC and CMDYC (ST-013-R3 7.1, p. 110: the lower-right corner, the display's last dot) and
	 * the user clipping table's (7.2, p. 112), width - 1 and height - 1; and the local coordinate table's CMDXA and
	 * CMDYA (7.3, p. 116), the display's centre, width / 2 and height / 2. The size is FIRST_STATE_TV_MODE's (or
	 * Janus's start's 320 by 224). */
	FIRST_STATE_VDP1_CMDT_DISPLAY,
	/* VDP1 register writes in order, each a register's offset from 100000H (vdp1/map.h's TVMR, FBCR, PTMR, EWDR,
	 * EWLR, EWRR: ST-013-R3 chapter 4, p. 33-47) and its value, written at once. */
	FIRST_STATE_VDP1_REGS,
	/* A function of the program's with its work, run at its place in the order. */
	FIRST_STATE_CALL
} first_state_kind_t;

/* A block of bytes a FIRST_STATE_BYTES step copies. */
typedef struct first_state_bytes {
	uint32_t address;
	const void *bytes;
	uint32_t size;
} first_state_bytes_t;

/* A register's offset from its chip's block and the word written there. */
typedef struct first_state_reg {
	uint16_t offset;
	uint16_t value;
} first_state_reg_t;

typedef struct first_state_step {
	first_state_kind_t kind;

	union {
		struct {
			vdp2_tvmd_horz_t horizontal;
			bool slave_restart;
		} clock;

		struct {
			const first_state_bytes_t *list;
			uint32_t count;
		} bytes;

		struct {
			uint32_t address;
			const uint16_t *words;
			uint32_t count;
		} words;

		/* FIRST_STATE_VDP2_REGS: FIRST_STATE_VDP2_REG_COUNT words. */
		const uint16_t *vdp2_regs;

		/* FIRST_STATE_VDP2_REG_WORDS and FIRST_STATE_VDP1_REGS. */
		struct {
			const first_state_reg_t *list;
			uint32_t count;
		} regs;

		struct {
			vdp2_tvmd_interlace_t interlace;
			vdp2_tvmd_horz_t horizontal;
			vdp2_tvmd_vert_t vertical;
		} tv_mode;

		struct {
			/* The tables first to first + count - 1; words[k] and masks[k] are table first + k's. */
			uint32_t first;
			uint32_t count;
			const uint16_t (*words)[FIRST_STATE_VDP1_CMDT_WORDS];
			const uint16_t *masks;
		} cmdt;

		struct {
			uint8_t system_clip;
			uint8_t user_clip;
			uint8_t local;
		} cmdt_display;

		callback_t call;
	};
} first_state_step_t;

/* The steps, run in order: count of them from steps. */
extern void first_state_set(const first_state_step_t *steps, uint32_t count);

/* The base state: one any program can take, written by gen_first_state_base.py into first-state-base.inc from the
 * state spec/sgl/system.md measured on the console's native emulator for a display of 320 by 224 ("The state
 * slInitSystem and the frames leave"), with what changes for 320 by 240, 320 by 256 and 704 by 480. What it sets:
 * NBG0 and NBG1 as 256-color cell planes, the VRAM cycle pattern and the two rotation parameter tables they take, a
 * grey and twelve blues in color RAM, and in VDP1 VRAM a system clipping, a user clipping and a local coordinate
 * table, an END table and 32 Gouraud shading tables of uniform grey. The values are the record's: what each one
 * is for, past its register's field, is not stated (spec/sgl/system.md). */

/* The 144 VDP2 registers for 320 by 224, 180000H to 18011EH. //? The words at 18000CH and 1800FEH, which ST-058-R2
 * 16.1 names no register for, are 0100 (the judge's verdict on #18, #259) and 0000: what 0100 is for is not in spec/
 * (#255). */
extern const uint16_t first_state_base_vdp2_regs[FIRST_STATE_VDP2_REG_COUNT];
/* What differs for 704 by 480 besides TVMD (which FIRST_STATE_TV_MODE gives): SPCTL's sprite type for a frame
 * buffer of 8 bits a dot (ST-058-R2 SPCTL; ST-013-R3 1.2, the high-resolution modes). */
extern const first_state_reg_t first_state_base_vdp2_regs_704x480[];
extern const uint32_t first_state_base_vdp2_regs_704x480_count;

/* The two rotation parameter tables in VDP2 VRAM (ST-058-R2 chapter 6, Data Configuration of the Rotation Parameter
 * Table, p. 153), and the bytes of them that differ for each other size measured. */
extern const first_state_bytes_t first_state_base_vdp2_vram[];
extern const uint32_t first_state_base_vdp2_vram_count;
extern const first_state_bytes_t first_state_base_vdp2_vram_320x240[];
extern const uint32_t first_state_base_vdp2_vram_320x240_count;
extern const first_state_bytes_t first_state_base_vdp2_vram_320x256[];
extern const uint32_t first_state_base_vdp2_vram_320x256_count;
extern const first_state_bytes_t first_state_base_vdp2_vram_704x480[];
extern const uint32_t first_state_base_vdp2_vram_704x480_count;

/* VDP1's command tables 0 to 3 and the words of each the base state writes (bit w for word w): 0 system clipping,
 * 1 user clipping, 2 local coordinates, 3 END (ST-013-R3 7.10, p. 132), its words after CMDCTRL the program's. The
 * clipping corner and the local coordinates are 320 by 224's: FIRST_STATE_VDP1_CMDT_DISPLAY gives them for any
 * size, the measured ones included (gen_first_state_base.py checks it). */
#define FIRST_STATE_BASE_VDP1_CMDT_COUNT        4
#define FIRST_STATE_BASE_VDP1_SYSTEM_CLIP       0
#define FIRST_STATE_BASE_VDP1_USER_CLIP         1
#define FIRST_STATE_BASE_VDP1_LOCAL             2
#define FIRST_STATE_BASE_VDP1_END               3
extern const uint16_t first_state_base_vdp1_cmdt[FIRST_STATE_BASE_VDP1_CMDT_COUNT][FIRST_STATE_VDP1_CMDT_WORDS];
extern const uint16_t first_state_base_vdp1_cmdt_masks[FIRST_STATE_BASE_VDP1_CMDT_COUNT];

/* 32 Gouraud shading tables of 4 words at the end of VDP1 VRAM, table k's four corners the grey k (RGB 5:5:5, k from
 * 0 to 31: ST-013-R3 5.3, p. 64). */
extern const uint32_t first_state_base_vdp1_greys_address;
extern const uint16_t first_state_base_vdp1_greys[];
extern const uint32_t first_state_base_vdp1_greys_count;

/* Color RAM's words (ST-058-R2 3.5, Color RAM Mode; RGB 5:5:5). */
extern const first_state_bytes_t first_state_base_cram[];
extern const uint32_t first_state_base_cram_count;

/* VDP1's registers: TVMR, FBCR, PTMR (draw at the frame change), EWDR, EWLR, EWRR, in that order. //? EWRR for the
 * other sizes is not in spec/ (#255): 320 by 224's. */
extern const first_state_reg_t first_state_base_vdp1_regs[];
extern const uint32_t first_state_base_vdp1_regs_count;

/* The cell set: 151 cells of 8 by 8 dots in 256 colors, 64 bytes each (ST-058-R2 4.4, Character Pattern), cell k
 * the dbgio font's character k + 1, a lit dot color 1 and the rest 0, written by gen_first_state_cells.py into
 * first-state-cells.inc and first-state-cells.bin. Copied 40H bytes past the start of an area of 64-byte cells, the
 * font's character c is the area's cell c. One copy in the program, which a program copies where it wants with
 * FIRST_STATE_BYTES steps. */
#define FIRST_STATE_CELLS_BYTES         9664
extern const uint8_t first_state_cells[FIRST_STATE_CELLS_BYTES];

__END_DECLS

#endif /* !_JANUS_KERNEL_SYS_FIRST_STATE_H_ */
