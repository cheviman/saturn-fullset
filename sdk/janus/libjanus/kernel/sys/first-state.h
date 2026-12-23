/**
 *    Name:         first-state.h
 *    Description:  A system's first state as the program describes it (#584): an ordered list of steps (the clock,
 *                  VDP2 VRAM cleared, bytes and words copied, the VDP2 register shadow, the TV mode with its
 *                  resolution, the shadow written to the VDP2, the VDP1's command tables and registers, a program's
 *                  own function), run in the order given; and the data any program can take for it: a base state
 *                  and a cell set
 *    Version:      0.3.0
 *    Created:      09-12-2026
 *    Modified:     22-12-2026 (0.3.0: the rotation parameter tables' screen start by the display's size,
 *                  FIRST_STATE_VDP2_ROTATION_START, #677)
 *                  21-12-2026 (0.2.2: what the manual says of color RAM's bytes, #926);
 *                  18-12-2026 (0.2.1: examples under ### Example, which clangd's hover shows as a title, #867);
 *                  09-12-2026
 *                  14-12-2026 (0.2.0: the TV mode's step may write TVMD at once with the display off, #568)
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

/// @file
/// @brief Ordered steps that set a system's first state: clock, VRAM clear, data copies, VDP2 and VDP1
/// registers,
/// command tables, display size, and program callbacks, run in order by first_state_set.
/// @details The base state and cell set are data a program places in its own steps.

#include <sys/cdefs.h>

#include <stdbool.h>
#include <stdint.h>

#include <sys/callback-list.h>

#include <vdp2/tvmd.h>

__BEGIN_DECLS

/* A command table's words that a step writes: CMDCTRL to CMDGRDA, the first 15 of its 16; the 16th is the table's
 * dummy word, which no command reads (ST-013-R3 5.4 Command Tables, p. 66, and chapter 6, p. 69). */
/// @brief Command table words a step writes: CMDCTRL to CMDGRDA, the first 15 of 16.
#define FIRST_STATE_VDP1_CMDT_WORDS     15

/* VDP2's registers, 180000H to 18011EH: 144 words, the register shadow's (ST-058-R2 16.1, p. 296-314; vdp2/map.h's
 * vdp2_ioregs_t). */
/// @brief Number of VDP2 register words in the shadow, 180000H to 18011EH (144 words).
#define FIRST_STATE_VDP2_REG_COUNT      144

/* What a step does. */
/// @brief What a first-state step does.
typedef enum first_state_kind {
	/* The system clock a horizontal resolution runs on, changed through the boot ROM's routine if the clock isn't
	 * that one already: the 320 mode's (26.8741 MHz on NTSC) for 320 and 640 dots, the 352 mode's (28.6364 MHz) for
	 * 352 and 704 (SMPC User's Manual ST-169-R1, 1.1 and Table 1.1, p. 3). Applications are forbidden from issuing
	 * this command directly and must instead invoke the SATURN boot ROM's clock-change routine (CKCHG352 p. 30,
	 * CKCHG320 p. 31): the routine leaves the slave SH-2 off and the VDP1, VDP2, SCU and SCSP at their power-on
	 * values, so the step starts the slave again (as cpu_dual had it, vdp2_tvmd_display_res_set's way) only when
	 * asked: a program whose chips start after the step leaves it off. */
	/// @brief Sets the system clock for a horizontal resolution through the boot ROM's routine.
	/// @details Starts the slave SH-2 only when slave_restart is set.
	FIRST_STATE_CLOCK,
	/* VDP2 VRAM's 512 KB cleared, 25E00000H to 25E7FFFFH (ST-058-R2 3.1, Address Map), by the C library's memset. */
	/// @brief Clears VDP2 VRAM (512 KB at 25E00000H) with memset.
	FIRST_STATE_VDP2_VRAM_CLEAR,
	/* Bytes copied to bus addresses, a list of blocks in order, each by the C library's memcpy: VDP2 VRAM takes the
	 * CPU's byte, word and longword writes (ST-058-R2 1.2, p. 3). Color RAM takes no bytes (the same page):
	 * a block there is word-aligned and a whole number of words, as the base state's, and Janus's memcpy then stores
	 * none (libc/string/memcpy.sx, #926). */
	/// @brief Copies blocks of bytes to bus addresses by memcpy, in order.
	FIRST_STATE_BYTES,
	/* 16-bit words written to a bus address one after another, a write each: VDP1 VRAM and its tables (ST-013-R3
	 * 2.1, VRAM, p. 19). */
	/// @brief Writes 16-bit words one after another to a bus address.
	FIRST_STATE_WORDS,
	/* The whole register shadow from 144 words, 180000H to 18011EH in order. */
	/// @brief Writes the whole 144-word VDP2 register shadow from a given array.
	FIRST_STATE_VDP2_REGS,
	/* Register words of the shadow: each a register's offset from 180000H (vdp2/map.h's names) and its value. */
	/// @brief Writes individual VDP2 register words by offset and value.
	FIRST_STATE_VDP2_REG_WORDS,
	/* TVMD's LSMD, VRESO and HRESO in the shadow (ST-058-R2 TVMD, p. 17), DISP and BDCLMD left as the shadow has
	 * them, and the display's size kept for vdp2_tvmd_display_res_get: the width HRESO gives (320, 352, 640, 704
	 * dots; 480 lines in the exclusive monitor modes), the height VRESO gives (224, 240 or 256 lines), twice that in
	 * double-density interlace (LSMD 11). The clock isn't changed: that is FIRST_STATE_CLOCK's. The VDP2 is written
	 * only with display_off_write: then TVMD alone, at once, the shadow's word with DISP 0, so the display goes off
	 * in the new mode while the rest of the state is written, and comes on with FIRST_STATE_VDP2_REGS_WRITE's
	 * shadow, whose DISP is the program's (#568). //? 256 lines on an NTSC console are not measured
	 * (vdp2_tvmd_display_res_set refuses them, #37): the step writes what the program describes. */
	/// @brief Sets TVMD fields (LSMD, VRESO, HRESO) in the shadow and records the display size.
	/// @details Does not write to VDP2 or change the clock.
	FIRST_STATE_TV_MODE,
	/* The shadow to the VDP2's registers now: 144 writes of a word, 180000H to 18011EH in order, each the word the
	 * shadow holds, the read-only TVSTAT, HCNT and VCNT among them (ST-058-R2 16.1: writes there change nothing). */
	/// @brief Writes the 144-word VDP2 register shadow to the hardware registers in order.
	FIRST_STATE_VDP2_REGS_WRITE,
	/* Command tables' words in VDP1 VRAM from its start, 32 bytes a table (ST-013-R3 5.4, p. 66): of each table,
	 * the words whose bit is set in its mask (bit w for word w, CMDCTRL's bit 0 to CMDGRDA's bit 14), in order; the
	 * others keep what VDP1 VRAM holds. */
	/// @brief Writes selected words of VDP1 command tables to VDP1 VRAM, guided by a per-table mask.
	FIRST_STATE_VDP1_CMDT,
	/* The coordinates that follow the display's size, written to three command tables in VDP1 VRAM: the system
	 * clipping table's CMDXC and CMDYC (ST-013-R3 7.1, p. 110: the lower-right corner, the display's last dot) and
	 * the user clipping table's (7.2, p. 112), width - 1 and height - 1; and the local coordinate table's CMDXA and
	 * CMDYA (7.3, p. 116), the display's centre, width / 2 and height / 2. The size is FIRST_STATE_TV_MODE's (or
	 * Janus's start's 320 by 224). */
	/// @brief Writes clipping and local coordinate table entries for the current display size.
	FIRST_STATE_VDP1_CMDT_DISPLAY,
	/* VDP1 register writes in order, each a register's offset from 100000H (vdp1/map.h's TVMR, FBCR, PTMR, EWDR,
	 * EWLR, EWRR: ST-013-R3 chapter 4, p. 33-47) and its value, written at once. */
	/// @brief Writes VDP1 registers in order by offset and value.
	FIRST_STATE_VDP1_REGS,
	/* A function of the program's with its work, run at its place in the order. */
	/// @brief Calls a program function with its work pointer at this point in the step order.
	FIRST_STATE_CALL,
	/* The screen start of both rotation parameter tables that follows the display's size: table A's, at the step's
	 * address in VDP2 VRAM, and table B's, VDP2_FIELDS_RPT_B_OFFSET (80H) past it (ST-058-R2 chapter 6, Data
	 * Configuration of the Rotation Parameter Table, p. 153). Of each, a 16-bit write to Xst's integer word, at
	 * +00H, of 256 - width / 4 and one to Yst's, at +04H, of 256 - height / 4: the display's size as
	 * FIRST_STATE_TV_MODE gives it (or Janus's start's 320 by 224). The rule is the four modes'
	 * spec/sgl/system.md measured (gen_first_state_base.py checks it against them); no other bytes of the tables
	 * change between those modes. */
	/// @brief Writes both rotation parameter tables' Xst and Yst as the display's size gives them.
	FIRST_STATE_VDP2_ROTATION_START
} first_state_kind_t;

/* A block of bytes a FIRST_STATE_BYTES step copies. */
/// @brief A block of bytes to copy to a bus address in a FIRST_STATE_BYTES step.
typedef struct first_state_bytes {
	/// @brief Destination bus address for the byte block.
	uint32_t address;
	/// @brief Pointer to the source bytes.
	const void *bytes;
	/// @brief Number of bytes to copy.
	uint32_t size;
} first_state_bytes_t;

/* A register's offset from its chip's block and the word written there. */
/// @brief A register offset from its chip's base and the word value to write.
typedef struct first_state_reg {
	/// @brief Register offset from the chip's base address.
	uint16_t offset;
	/// @brief The 16-bit value to write at the offset.
	uint16_t value;
} first_state_reg_t;

/// @brief One step of a first-state sequence: a kind and its parameters in a union.
typedef struct first_state_step {
	/// @brief The kind of step, which selects which union member is active.
	first_state_kind_t kind;

	union {
		/// @brief Parameters for FIRST_STATE_CLOCK.
		struct {
			/// @brief Horizontal resolution the clock is set for.
			vdp2_tvmd_horz_t horizontal;
			/// @brief When true, starts the slave SH-2 after the clock change.
			bool slave_restart;
		} clock; ///< FIRST_STATE_CLOCK: the clock step's parameters.

		/// @brief Parameters for FIRST_STATE_BYTES.
		struct {
			/// @brief Array of byte blocks to copy, in order.
			const first_state_bytes_t *list;
			/// @brief Number of byte blocks in the list for a FIRST_STATE_BYTES step.
			uint32_t count;
		} bytes; ///< FIRST_STATE_BYTES: blocks of bytes copied to bus addresses in order.

		/// @brief FIRST_STATE_WORDS: 16-bit words written to a bus address one after another.
		struct {
			/// @brief Bus address where the words are written.
			uint32_t address;
			/// @brief Pointer to the 16-bit words to write.
			const uint16_t *words;
			/// @brief Number of 16-bit words to write.
			uint32_t count;
		} words; ///< FIRST_STATE_WORDS: 16-bit words written one after another.

		/* FIRST_STATE_VDP2_REGS: FIRST_STATE_VDP2_REG_COUNT words. */
		/// @brief FIRST_STATE_VDP2_REGS: the 144-word VDP2 register shadow (180000H to 18011EH).
		const uint16_t *vdp2_regs;

		/* FIRST_STATE_VDP2_REG_WORDS and FIRST_STATE_VDP1_REGS. */
		/// @brief FIRST_STATE_VDP2_REG_WORDS and FIRST_STATE_VDP1_REGS: register offset-value pairs.
		struct {
			/// @brief Pointer to the array of register offset-value pairs.
			const first_state_reg_t *list;
			/// @brief Number of register offset-value pairs in the list.
			uint32_t count;
		} regs; ///< FIRST_STATE_VDP2_REG_WORDS and FIRST_STATE_VDP1_REGS.

		/// @brief FIRST_STATE_TV_MODE: interlace, horizontal and vertical resolution for TVMD.
		struct {
			/// @brief Interlace mode written to TVMD's LSMD.
			vdp2_tvmd_interlace_t interlace;
			/// @brief Horizontal resolution written to TVMD's HRESO.
			vdp2_tvmd_horz_t horizontal;
			/// @brief Vertical resolution written to TVMD's VRESO.
			vdp2_tvmd_vert_t vertical;
			/// @brief Also write TVMD to the VDP2 now, the shadow's word with DISP (bit 15) at 0 (#568).
			bool display_off_write;
		} tv_mode; ///< FIRST_STATE_TV_MODE: TVMD fields and the display size they give.

		/// @brief FIRST_STATE_VDP1_CMDT: command table words in VDP1 VRAM selected by a mask.
		struct {
			/* The tables first to first + count - 1; words[k] and masks[k] are table first + k's. */
			/// @brief Index of the first command table in VDP1 VRAM.
			uint32_t first;
			/// @brief Number of command tables written (tables first to first + count - 1).
			uint32_t count;
			/// @brief Array of command table words, FIRST_STATE_VDP1_CMDT_WORDS (15) per table.
			const uint16_t (*words)[FIRST_STATE_VDP1_CMDT_WORDS];
			/// @brief Bitmask per table: bit w set writes word w (bit 0 CMDCTRL to bit 14 CMDGRDA).
			const uint16_t *masks;
		} cmdt; ///< FIRST_STATE_VDP1_CMDT: selected command table words written to VDP1 VRAM.

		/// @brief FIRST_STATE_VDP1_CMDT_DISPLAY: table indices for clipping and local coordinates.
		struct {
			/// @brief Index of the system clipping table whose CMDXC and CMDYC are written.
			uint8_t system_clip;
			/// @brief Index of the user clipping table whose CMDXC and CMDYC are written.
			uint8_t user_clip;
			/// @brief Index of the local coordinate table whose CMDXA and CMDYA are written.
			uint8_t local;
		} cmdt_display; ///< FIRST_STATE_VDP1_CMDT_DISPLAY: display-size coordinates to three tables.

		/// @brief FIRST_STATE_CALL: a program's callback run at this step's position.
		callback_t call;

		/// @brief FIRST_STATE_VDP2_ROTATION_START: the rotation parameter tables whose Xst and Yst are written.
		struct {
			/// @brief Table A's bus address in VDP2 VRAM; table B is 80H past it.
			uint32_t address;
		} rotation_start; ///< FIRST_STATE_VDP2_ROTATION_START: the tables' screen start by the display's size.
	};
} first_state_step_t;

/* The steps, run in order: count of them from steps. */
/// @brief Runs an ordered list of first-state steps, each as its kind says, and nothing else.
/// @chip VDP1, VDP2 (VRAM, registers, command tables), system clock
/// @param steps Array of steps to run in order.
/// @param count Number of steps in the array.
///
/// ### Example
/// @code{.c}
/// first_state_step_t s;
/// s.kind = FIRST_STATE_VDP2_VRAM_CLEAR;
/// first_state_set(&s, 1);
/// @endcode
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
/// @brief The 144 VDP2 register shadow words for 320 by 224, 180000H to 18011EH in order.
extern const uint16_t first_state_base_vdp2_regs[FIRST_STATE_VDP2_REG_COUNT];
/* What differs for 704 by 480 besides TVMD (which FIRST_STATE_TV_MODE gives): SPCTL's sprite type for a frame
 * buffer of 8 bits a dot (ST-058-R2 SPCTL; ST-013-R3 1.2, the high-resolution modes). */
/// @brief VDP2 register words that differ for 704 by 480 besides TVMD (e.g. SPCTL sprite type).
extern const first_state_reg_t first_state_base_vdp2_regs_704x480[];
/// @brief Number of entries in first_state_base_vdp2_regs_704x480.
extern const uint32_t first_state_base_vdp2_regs_704x480_count;

/* The two rotation parameter tables in VDP2 VRAM (ST-058-R2 chapter 6, Data Configuration of the Rotation Parameter
 * Table, p. 153), and the bytes of them that differ for each other size measured. */
/// @brief The two rotation parameter tables in VDP2 VRAM for 320 by 224, as byte blocks.
extern const first_state_bytes_t first_state_base_vdp2_vram[];
/// @brief Number of entries in first_state_base_vdp2_vram.
extern const uint32_t first_state_base_vdp2_vram_count;
/// @brief VDP2 VRAM byte blocks that differ for 320 by 240 from the 320 by 224 base.
extern const first_state_bytes_t first_state_base_vdp2_vram_320x240[];
/// @brief Number of entries in first_state_base_vdp2_vram_320x240.
extern const uint32_t first_state_base_vdp2_vram_320x240_count;
/// @brief VDP2 VRAM byte blocks that differ for 320 by 256 from the 320 by 224 base.
extern const first_state_bytes_t first_state_base_vdp2_vram_320x256[];
/// @brief Number of entries in first_state_base_vdp2_vram_320x256.
extern const uint32_t first_state_base_vdp2_vram_320x256_count;
/// @brief VDP2 VRAM byte blocks that differ for 704 by 480 from the 320 by 224 base.
extern const first_state_bytes_t first_state_base_vdp2_vram_704x480[];
/// @brief Number of entries in first_state_base_vdp2_vram_704x480.
extern const uint32_t first_state_base_vdp2_vram_704x480_count;

/* VDP1's command tables 0 to 3 and the words of each the base state writes (bit w for word w): 0 system clipping,
 * 1 user clipping, 2 local coordinates, 3 END (ST-013-R3 7.10, p. 132), its words after CMDCTRL the program's. The
 * clipping corner and the local coordinates are 320 by 224's: FIRST_STATE_VDP1_CMDT_DISPLAY gives them for any
 * size, the measured ones included (gen_first_state_base.py checks it). */
/// @brief Number of base-state VDP1 command tables: system clip, user clip, local, END.
#define FIRST_STATE_BASE_VDP1_CMDT_COUNT        4
/// @brief Index of the system clipping table (table 0) in first_state_base_vdp1_cmdt.
#define FIRST_STATE_BASE_VDP1_SYSTEM_CLIP       0
/// @brief Index of the user clipping table (table 1) in first_state_base_vdp1_cmdt.
#define FIRST_STATE_BASE_VDP1_USER_CLIP         1
/// @brief Index of the local coordinate table (table 2) in first_state_base_vdp1_cmdt.
#define FIRST_STATE_BASE_VDP1_LOCAL             2
/// @brief Index of the END table (table 3) in first_state_base_vdp1_cmdt.
#define FIRST_STATE_BASE_VDP1_END               3
/// @brief Base-state VDP1 command table words, 15 per table, 4 tables (320 by 224 values).
extern const uint16_t first_state_base_vdp1_cmdt[FIRST_STATE_BASE_VDP1_CMDT_COUNT][FIRST_STATE_VDP1_CMDT_WORDS];
/// @brief Bit mask per table: bit w set means word w is written in a FIRST_STATE_VDP1_CMDT step.
extern const uint16_t first_state_base_vdp1_cmdt_masks[FIRST_STATE_BASE_VDP1_CMDT_COUNT];

/* 32 Gouraud shading tables of 4 words at the end of VDP1 VRAM, table k's four corners the grey k (RGB 5:5:5, k from
 * 0 to 31: ST-013-R3 5.3, p. 64). */
/// @brief Bus address where the 32 Gouraud shading tables are placed in VDP1 VRAM.
extern const uint32_t first_state_base_vdp1_greys_address;
/// @brief 32 Gouraud shading tables of 4 words each, table k's corners the grey k (RGB 5:5:5).
extern const uint16_t first_state_base_vdp1_greys[];
/// @brief Number of uint16_t words in first_state_base_vdp1_greys (128).
extern const uint32_t first_state_base_vdp1_greys_count;

/* Color RAM's words (ST-058-R2 3.5, Color RAM Mode; RGB 5:5:5). */
/// @brief The base state's colour RAM: one block of 15 words (RGB 5:5:5) from 0x25F00002.
extern const first_state_bytes_t first_state_base_cram[];
/// @brief Number of entries in first_state_base_cram.
extern const uint32_t first_state_base_cram_count;

/* VDP1's registers: TVMR, FBCR, PTMR (draw at the frame change), EWDR, EWLR, EWRR, in that order. //? EWRR for the
 * other sizes is not in spec/ (#255): 320 by 224's. */
/// @brief VDP1 register words in order: TVMR, FBCR, PTMR, EWDR, EWLR, EWRR (320 by 224 values).
extern const first_state_reg_t first_state_base_vdp1_regs[];
/// @brief Number of entries in first_state_base_vdp1_regs.
extern const uint32_t first_state_base_vdp1_regs_count;

/* The cell set: 151 cells of 8 by 8 dots in 256 colors, 64 bytes each (ST-058-R2 4.4, Character Pattern), cell k
 * the dbgio font's character k + 1, a lit dot color 1 and the rest 0, written by gen_first_state_cells.py into
 * first-state-cells.inc and first-state-cells.bin. Copied 40H bytes past the start of an area of 64-byte cells, the
 * font's character c is the area's cell c. One copy in the program, which a program copies where it wants with
 * FIRST_STATE_BYTES steps. */
/// @brief Total bytes of the cell set: 151 cells of 8 by 8 dots in 256 colors, 64 bytes each.
#define FIRST_STATE_CELLS_BYTES         9664
/// @brief The cell set: 151 cells of 8 by 8 dots, cell k the dbgio font's character k + 1.
extern const uint8_t first_state_cells[FIRST_STATE_CELLS_BYTES];

__END_DECLS

#endif /* !_JANUS_KERNEL_SYS_FIRST_STATE_H_ */
