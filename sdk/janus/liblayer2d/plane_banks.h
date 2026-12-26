/**
 *    Name:         plane_banks.h
 *    Description:  The VDP2's VRAM banks and cycle patterns worked out from the normal scroll screens in use
 *                  (#123): which bank holds each screen's pattern names, characters (or bit map) and the
 *                  vertical cell scroll tables, and which timing of each bank reads what, every rule from the
 *                  VDP2 manual (ST-058-R2), cited in plane_banks.c. sdk/tests/layer2d/plane_banks.py is the
 *                  same rules written apart, and judges this file's plans.
 *    Version:      0.6.1
 *    Created:      23-11-2026
 *    Modified:     26-12-2026 (0.6.1: no bit map in the last bank of data that spans banks, #1067);
 *                  26-12-2026 (0.6.0: cg_shared, a screen that reads another's characters, #1057);
 *                  25-12-2026 (0.5.3: which timings a CPU bank gets, #1038);
 *                  18-12-2026 (0.5.2: an example for every function, #44);
 *                  13-12-2026 (0.5.1: a doc comment for every public name, #44);
 *                  30-11-2026
 *    Author:       Sebastian Toyos
 */

/**
 * @file
 * @brief The VDP2's VRAM banks and cycle patterns worked out from the normal scroll screens in use (#123): which bank
 * holds each screen's pattern names, characters (or bit map) and the vertical cell scroll tables, and which timing of
 * each bank reads what, every rule from the VDP2 manual (ST-058-R2), cited in plane_banks.c.
 * sdk/tests/layer2d/plane_banks.py is the same rules written apart, and judges this file's plans.
 */

#ifndef _LAYER2D_PLANE_BANKS_H_
#define _LAYER2D_PLANE_BANKS_H_

#include <stdbool.h>
#include <stdint.h>

#include <sys/cdefs.h>

#include <vdp2/vram.h>

__BEGIN_DECLS

/// NBG0 to NBG3. The rotation screens are not planned here: a bank RAMCTL gives to RBG0, and B0 and B1 while
/// RBG1 is displayed, take no cycle pattern (p. 31), and #124 adds them.
/// //? Whether RBG0's and RBG1's pattern names count for the two banks of p. 33 (pn_bank below): Figure 3.3 is
/// drawn in the cycle pattern registers' timings, which those banks don't use, and p. 33 doesn't say.
#define PLANE_BANKS_SCREENS	4
/// Both VRAM-A and VRAM-B split in two (RAMCTL VRAMD and VRBMD, p. 45), as Janus's __vdp2_vram_init leaves
/// them (vdp2_vram.c): four banks of 20000H bytes (Figure 3.1, p. 27). The plan is made for that only.
#define PLANE_BANKS_BANKS	4
/**
 * The size in bytes of one VRAM bank: 20000H, each of the four banks VRAM-A and VRAM-B split into (Figure 3.1, p. 27).
 */
#define PLANE_BANKS_BANK_SIZE	0x20000UL
/// A bank the plan chooses, in plane_banks_screen_t and plane_banks_screens_t.
#define PLANE_BANKS_ANY		0xFF
/// No bank: in plane_banks_plan_t, a screen that is off, a bit map's pattern names, unused vertical cell
/// scroll tables.
#define PLANE_BANKS_NONE	0xFE

/// NBG3 is dbgio's screen while dbgio is started with its default parameters (dbgio/dbgio.h, #345).
#define PLANE_BANKS_DBGIO_SCREEN	3

/// plane_banks_screen_t's cg_shared: this screen reads NBGn's characters (#1057).
#define PLANE_BANKS_CG_SHARED(n)	((uint8_t)((n) + 1))

/// The character (or bit map) colour counts (CHCTLA/CHCTLB, pp. 59-61).
typedef enum plane_banks_colours {
	/** The character (or bit map) colour count of 16 (CHCTLA/CHCTLB, pp. 59-61). */
	PLANE_BANKS_COLOURS_16,
	/** The character (or bit map) colour count of 256 (CHCTLA/CHCTLB, pp. 59-61). */
	PLANE_BANKS_COLOURS_256,
	/** The character (or bit map) colour count of 2048 (CHCTLA/CHCTLB, pp. 59-61). */
	PLANE_BANKS_COLOURS_2048,
	/** The character (or bit map) colour count of 32768 (CHCTLA/CHCTLB, pp. 59-61). */
	PLANE_BANKS_COLOURS_32768,
	/** The character (or bit map) colour count of 16770000 (CHCTLA/CHCTLB, pp. 59-61). */
	PLANE_BANKS_COLOURS_16770000,
	/** The number of colour counts in the enumeration. */
	PLANE_BANKS_COLOURS_COUNT
} plane_banks_colours_t;

/// One normal scroll screen as it will be displayed.
typedef struct plane_banks_screen {
	/** True when the screen is displayed, false when it is off. */
	bool on;
	/// Bit map format (NBG0 and NBG1 only, CHCTLA p. 59); cell format when false.
	bool bitmap;
	/** The character or bit map colour count (CHCTLA/CHCTLB, pp. 59-61). */
	plane_banks_colours_t colours;
	/// ZMCTL's designation (p. 129): 1, 2 (up to 1/2) or 4 (up to 1/4); NBG0 and NBG1 only.
	uint8_t reduction;
	/// Vertical cell scroll (p. 35): NBG0 and NBG1 in cell format only.
	bool vcs;
	/// Bytes of the pattern name tables (cell format) and of the characters or the bit map, each placed from
	/// the start of its first bank; data larger than a bank takes the banks after it. A bit map's own bytes:
	/// it starts at its bank's start (Table 4.11, p. 97), so the plan puts one a bank and other data after it
	/// (#214). Data that goes on into the next bank takes that one from its start, so no bit map goes there and
	/// other data goes after it (#1067).
	uint32_t pn_size;
	/**
	 * Bytes of characters or bit map, placed from the start of its first bank; data larger than a bank takes the
	 * banks after it.
	 */
	uint32_t cg_size;
	/// The data's first bank (vdp2_vram_bank_t) where the program has placed it, or PLANE_BANKS_ANY. The four
	/// screens' pattern name tables take two banks at most between them, one of VRAM-A0 and VRAM-B0 and one of
	/// VRAM-A1 and VRAM-B1 (p. 33, Figure 3.3; #341), every bank that tables larger than one go through
	/// included; characters and bit maps go in any bank. The plan chooses banks that keep this, and refuses
	/// fixed ones that don't (PLANE_BANKS_LACK_READS).
	uint8_t pn_bank;
	/**
	 * The first bank (vdp2_vram_bank_t) of the characters or bit map where the program placed it, or
	 * PLANE_BANKS_ANY to let the plan choose.
	 */
	uint8_t cg_bank;
	/// The characters (or bit map) are the ones an earlier screen reads: PLANE_BANKS_CG_SHARED(n) for NBGn's, 0
	/// for the screen's own (#1057). Both screens' data starts at one address, so their bytes are counted once, the
	/// most any screen of the group reads (each says its own in cg_size), while each screen's reads are planned in
	/// every bank its own bytes go through: two screens cost the bank's timings twice and its room once. NBGn must be
	/// displayed, come before this screen, share no other's, and be a bit map if this one is and cells if it isn't
	/// (PLANE_BANKS_LACK_SETTING); the two may differ in colours. The bank is NBGn's: this screen's cg_bank isn't
	/// looked at, and the plan's gives NBGn's.
	uint8_t cg_shared;
} plane_banks_screen_t;

/**
 * A set of four normal scroll screens (NBG0 to NBG3) with their display mode, vertical cell scroll tables, CPU access
 * and reserved bytes, fed to plane_banks_work_out() or plane_banks_set().
 */
typedef struct plane_banks_screens {
	/** The four screens, NBG0 to NBG3; NBG3 must be off when dbgio is started (#345). */
	plane_banks_screen_t nbg[PLANE_BANKS_SCREENS];
	/// Hi-res or exclusive monitor mode (TVMD HRESO 010B to 111B): four timings a cycle, not eight (p. 31).
	bool hires;
	/// The vertical cell scroll tables of NBG0 and NBG1, which share a bank (Figure 3.5, p. 35).
	uint32_t vcs_size;
	/**
	 * The first bank (vdp2_vram_bank_t) of the vertical cell scroll tables shared by NBG0 and NBG1 (Figure 3.5, p.
	 * 35), or PLANE_BANKS_ANY to let the plan choose.
	 */
	uint8_t vcs_bank;
	/// Bit n: the CPU reads or writes bank n (vdp2_vram_bank_t) during the display, so it needs timings
	/// there (p. 35). Every timing no screen reads, in that bank or in the other half of its VRAM (A0 and A1, B0
	/// and B1), goes to the CPU. At one the other half reads, the bank has no access: on the console a CPU timing
	/// takes the other half's read, and its screen isn't displayed (#1038).
	uint8_t cpu_banks;
	/// Bytes at the end of each bank (vdp2_vram_bank_t) the program keeps for itself, which the plan gives
	/// no screen's data (#179): the bank holds the 20000H less these. Janus's dbgio keeps VRAM-B1's last
	/// 4000H (its characters from 7C000H, its page from 7E000H: kernel/dbgio/devices/vdp2.c), and a back
	/// screen table is a word where the program puts it, often a bank's last (7FFFEH in liblayer2d's tests).
	/// A bank kept whole holds nothing.
	uint32_t reserved[PLANE_BANKS_BANKS];
	/// dbgio is started with its default parameters, so its reads are planned with the screens' (#345). NBG3 is
	/// dbgio's, at 16 colours, with its pattern names and its characters in VRAM-B1. nbg[3] must be off.
	/// reserved[3] is taken as dbgio_vdp2_default_size() at least, dbgio's bytes (4000H, 6000H on a screen of 640
	/// or 704 dots, #444). dbgio_vdp2_default_started() says whether it is
	/// started, and plane_banks_set refuses a set that says otherwise. plane_layer_set fills this in by itself.
	bool dbgio;
} plane_banks_screens_t;

/**
 * The plan the banks work out: which bank holds each screen's pattern names and characters, the vertical cell scroll
 * bank, and the four banks' cycle pattern words.
 */
typedef struct plane_banks_plan {
	/// The first bank of each screen's pattern names and characters (or bit map), PLANE_BANKS_NONE for none.
	/// With dbgio, NBG3's are VRAM-B1 (#345).
	uint8_t pn_bank[PLANE_BANKS_SCREENS];
	/**
	 * The first bank of each screen's characters or bit map, PLANE_BANKS_NONE for a screen that is off or a bit
	 * map's pattern names.
	 */
	uint8_t cg_bank[PLANE_BANKS_SCREENS];
	/** The first bank of the vertical cell scroll tables, PLANE_BANKS_NONE when no screen uses them. */
	uint8_t vcs_bank;
	/// The four banks' cycle pattern words, as Janus writes them (vdp2_vram_cycp_set).
	vdp2_vram_cycp_t cycp;
} plane_banks_plan_t;

/// What keeps a set of screens from being fed, in the order the plan looks.
typedef enum plane_banks_lack {
	/// Nothing: the plan is made.
	PLANE_BANKS_FED,
	/// The screen asks what its registers can't name: its colours, a bit map, a reduction, the vertical
	/// cell scroll (CHCTLA/CHCTLB pp. 59-61, ZMCTL p. 129, Table 3.3 p. 34, p. 35). Or it shares the characters of a
	/// screen that has none to share (cg_shared, #1057).
	PLANE_BANKS_LACK_SETTING,
	/// Another screen's colours (p. 61) or reduction (Table 5.2, p. 130) take this one off the display.
	PLANE_BANKS_LACK_DISPLAY,
	/// This screen's data fits in no bank beside the screens before it and the bytes the program keeps.
	PLANE_BANKS_LACK_SPACE,
	/// The banks have no timings this screen's reads may take beside the screens before it (Tables 3.2 to
	/// 3.4, Figures 3.3 and 3.5). Pattern names in a third bank are this one (#341), not LACK_SPACE: the bank
	/// holds them, but Figure 3.3 gives their reads none of its timings, free or not.
	PLANE_BANKS_LACK_READS,
	/// The screens are fed, but this CPU bank has no timing left for the CPU, one that no screen reads in either
	/// half of its VRAM (#1038).
	PLANE_BANKS_LACK_CPU,
	/// The set and dbgio don't agree on NBG3 (#345): it is asked for and it is dbgio's (looked at before all the
	/// rest), or, from plane_banks_set only, the set's dbgio isn't whether dbgio is started.
	PLANE_BANKS_LACK_DBGIO
} plane_banks_lack_t;

/** Why a set of screens could not be fed: the kind of fault and which screen or bank it concerns. */
typedef struct plane_banks_fail {
	/** The kind of fault that stopped the plan. */
	plane_banks_lack_t lack;
	/// The screen (0 for NBG0 to 3 for NBG3), or the bank for PLANE_BANKS_LACK_CPU. With dbgio, NBG3 is
	/// dbgio's: its LACK_READS are pattern names that can only be in VRAM-A1, or no two timings left in
	/// VRAM-B1.
	uint8_t which;
} plane_banks_fail_t;

/// Works out the plan for the screens. The first fault in screen order names the screen: a setting, then a
/// screen taken off the display, then the first screen that can't be fed with the ones before it (space or
/// reads), then the first CPU bank that leaves no plan. The plan is filled only when nothing lacks.
///
/// @param screens The set of screens to work out a plan for.
/// @param plan Filled with the plan only when nothing lacks.
/// @return The first fault in screen order, or PLANE_BANKS_FED when the plan is filled.
///
/// ### Example
/// @code{.c}
/// plane_banks_screens_t screens = { 0 };
/// screens.nbg[0].on = true;
/// screens.nbg[0].colours = PLANE_BANKS_COLOURS_256;
/// screens.nbg[0].reduction = 1;
/// screens.nbg[0].pn_bank = screens.nbg[0].cg_bank = PLANE_BANKS_ANY;
/// plane_banks_plan_t plan;
/// plane_banks_fail_t fail = plane_banks_work_out(&screens, &plan);
/// if (fail.lack != PLANE_BANKS_FED) {
/// 	// fail says what is short
/// }
/// // NBG1 over the same characters: their bytes are counted once
/// screens.nbg[1] = screens.nbg[0];
/// screens.nbg[1].cg_shared = PLANE_BANKS_CG_SHARED(0);
/// fail = plane_banks_work_out(&screens, &plan);
/// @endcode
extern plane_banks_fail_t plane_banks_work_out(const plane_banks_screens_t *screens,
    plane_banks_plan_t *plan);

/// Checks a plan, made here or not, against every rule: true when the VDP2 can display the screens with it.
///
/// @param screens The set of screens to check the plan against.
/// @param plan The plan to check, made here or not.
/// @return true when the VDP2 can display the screens with the plan.
///
/// ### Example
/// @code{.c}
/// extern const plane_banks_screens_t screens; // the program's screens
/// extern const plane_banks_plan_t plan; // its own plan for them
/// if (!plane_banks_check(&screens, &plan)) {
/// 	// the plan doesn't work for those screens
/// }
/// @endcode
extern bool plane_banks_check(const plane_banks_screens_t *screens, const plane_banks_plan_t *plan);

/// Works out the plan and writes its cycle patterns into Janus's VDP2 registers (vdp2_vram_cycp_set; the
/// VDP2 gets them at the next vdp2_sync). A set of screens the banks can't feed stops with an assert naming
/// the screen, or the CPU bank, and what it lacks; without asserts (a release build) nothing is written and
/// the fault is returned. A set that is wrong about whether dbgio is started stops it the same way (#345): its
/// patterns would remove dbgio's reads, or have reads for a screen dbgio isn't using.
///
/// @param screens The set of screens to work out and write.
/// @param plan Filled with the plan; written to the VDP2 registers only when nothing lacks.
/// @return PLANE_BANKS_FED when the plan is written, otherwise the fault that stopped it.
///
/// ### Example
/// @code{.c}
/// plane_banks_screens_t screens = { 0 };
/// screens.nbg[0].on = true;
/// screens.nbg[0].colours = PLANE_BANKS_COLOURS_256;
/// screens.nbg[0].reduction = 1;
/// screens.nbg[0].pn_bank = screens.nbg[0].cg_bank = PLANE_BANKS_ANY;
/// plane_banks_plan_t plan;
/// plane_banks_fail_t fail = plane_banks_set(&screens, &plan);
/// @endcode
extern plane_banks_fail_t plane_banks_set(const plane_banks_screens_t *screens, plane_banks_plan_t *plan);

/// The bytes kept at the end of a bank: the program's (reserved), or dbgio's in its bank when dbgio is started
/// and they are more (#345).
///
/// @param bank The bank to check, 0 for VRAM-A0 to 3 for VRAM-B1.
/// @param reserved The bytes the program reserves at the end of the bank.
/// @return The bytes kept at the end of the bank: the program's, or dbgio's in its bank when dbgio is started and they
/// 	        are more.
///
/// ### Example
/// @code{.c}
/// uint32_t kept = plane_banks_kept(3, 0x4000); // bank 3's end, with dbgio's pages there
/// @endcode
extern uint32_t plane_banks_kept(uint8_t bank, uint32_t reserved);

__END_DECLS

#endif /* !_LAYER2D_PLANE_BANKS_H_ */
