/**
 *    Name:         plane_banks.c
 *    Description:  The implementation of plane_banks.h (#123): the VDP2 manual's rules for the VRAM reads of
 *                  NBG0 to NBG3, the check of a plan against them, and the search that places each screen's
 *                  data in a bank and its reads in the cycle patterns. The same rules and the same search as
 *                  sdk/tests/layer2d/plane_banks.py, which judges this file's plans in plane_banks_test.
 *    Version:      0.7.0
 *    Created:      23-11-2026
 *    Modified:     26-12-2026 (0.7.0: a screen that reads another's characters, #1057);
 *                  25-12-2026 (0.6.0: a timing is the CPU's only where neither half of its VRAM is read, #1038);
 *                  30-11-2026
 *    Author:       Sebastian Toyos
 */

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include <dbgio/dbgio.h>
#include <vdp2/vram.h>

#include "plane_banks.h"

// p. 31 (3.3): a cycle is eight accesses in the normal modes, four in hi-res and exclusive monitor modes,
// where the registers' T4-T7 are out of the enabled range (Figure 3.3, p. 33). The plan writes no access
// there.
#define _TIMINGS_NORMAL		8
#define _TIMINGS_HIRES		4
// p. 38: each bank's eight 4-bit commands, T0 in bits 15-12 of its L register, which is the upper half of
// the 32-bit word Janus writes (vdp2_vram_cycp_bank_t's raw).
#define _CMD_BITS		4
#define _CMD_MASK		0xFU
#define _WORD_BITS		32

// Table 3.5 (p. 40): the access commands. 8H-BH are not commands.
#define _CMD_PN			0x0	// + screen: pattern name data read
#define _CMD_CG			0x4	// + screen: character (or bit map) pattern data read
#define _CMD_ILLEGAL_FIRST	0x8
#define _CMD_ILLEGAL_LAST	0xB
#define _CMD_VCS		0xC	// + screen (NBG0, NBG1): reads vertical cell scroll table data
#define _CMD_CPU		0xE	// CPU read/write
#define _CMD_NA			0xF	// no access

// ZMCTL (p. 129): the reductions, by their denominator, and their index in the tables below.
#define _REDUCTION_X1		1
#define _REDUCTION_HALF		2
#define _REDUCTION_QUARTER	4
#define _STEPS			3

// NBG0 and NBG1: the screens with a bit map, a reduction and the vertical cell scroll.
#define _SCREENS_ZOOM		2

// The pieces of data a plan places: two a screen and the vertical cell scroll tables.
#define _ITEMS_MAX		((2 * PLANE_BANKS_SCREENS) + 1)

#define _BIT(n)			(1U << (n))

// CHCTLA/CHCTLB (pp. 59-61): the colour counts each screen's NxCHCN bits can name, one bit a
// plane_banks_colours_t. NBG0's 16,770,000 colours are "setting not allowed" in hi-res and exclusive monitor
// modes (p. 60).
static const uint8_t _screen_colours[PLANE_BANKS_SCREENS] = {
	_BIT(PLANE_BANKS_COLOURS_16) | _BIT(PLANE_BANKS_COLOURS_256) | _BIT(PLANE_BANKS_COLOURS_2048) |
	    _BIT(PLANE_BANKS_COLOURS_32768) | _BIT(PLANE_BANKS_COLOURS_16770000),
	_BIT(PLANE_BANKS_COLOURS_16) | _BIT(PLANE_BANKS_COLOURS_256) | _BIT(PLANE_BANKS_COLOURS_2048) |
	    _BIT(PLANE_BANKS_COLOURS_32768),
	_BIT(PLANE_BANKS_COLOURS_16) | _BIT(PLANE_BANKS_COLOURS_256),
	_BIT(PLANE_BANKS_COLOURS_16) | _BIT(PLANE_BANKS_COLOURS_256)
};

// p. 33 (3.3) and Figure 3.3 ("only one can be selected"): a cycle reads pattern names from two banks at most,
// one of VRAM-A0 and VRAM-B0 and one of VRAM-A1 and VRAM-B1, whatever the screens and the timings. A bank and
// the one that shuts it out are this far apart (vdp2_vram_bank_t's order: A0, A1, B0, B1). With all four, the
// console lost NBG0's and NBG1's, in A0 and A1 (photos, 29-11-2026, #169; #341).
//? Which ones it loses in general, by bank or by screen, is #342's.
#define _PN_RIVAL		2

// The other half of a bank's VRAM (Figure 3.1, p. 27; the same order), as an exclusive or. On the console a "CPU
// read/write" command in one half at timing T takes that timing from the other half: a screen's read set there at T
// is not made, and the screen isn't displayed (US Model 2, videos of 30-11 and 01-12-2026, docs/decisions.md). So a
// timing is the CPU's only where neither half is read, and stays at no access where the other half is (#1038).
//? Measured with B0 taking pattern name and character reads from B1. B1 taking from B0, VRAM-A's halves and the
//? vertical cell scroll's reads are not; the rule is held for all of them: at worst the CPU has a timing less or a set is refused, never a screen lost.
#define _OTHER_HALF		1

// Table 3.2 (p. 33): pattern name data reads a cycle, by reduction.
static const uint8_t _pn_reads[_STEPS] = { 1, 2, 4 };
// Table 3.3 (p. 34): character (or bit map) pattern data reads a cycle, by colours and reduction; 0 where the
// table has no column, a reduction those colours can't take.
static const uint8_t _cg_reads[PLANE_BANKS_COLOURS_COUNT][_STEPS] = {
	{ 1, 2, 4 },	// 16 colours
	{ 2, 4, 0 },	// 256 colours
	{ 4, 0, 0 },	// 2048 colours
	{ 4, 0, 0 },	// 32,768 colours
	{ 8, 0, 0 }	// 16,770,000 colours
};
// p. 34, under Table 3.4: at x1 the limits bind when the pattern data read access count is two or
// more; reduced, the x1 number of reads must observe them through a single pattern name data read
// access. Read as the emulator reads it (docs/decisions.md, #130): each pattern name read's range holds that
// many of the screen's character reads; Figure 3.4's note counts the same way.
#define _CG_LIMITED_FROM	2

// Table 3.4 (p. 34): the timings a character read may take, given the timing of the screen's pattern name
// read, one bit a timing (bit k = Tk).
static const uint8_t _cg_range_normal[_TIMINGS_NORMAL] = {
	0xF7,	// T0: T0-T2, T4-T7
	0xEF,	// T1: T0-T3, T5-T7
	0xCF,	// T2: T0-T3, T6-T7
	0x8F,	// T3: T0-T3, T7
	0x0F,	// T4: T0-T3
	0x0E,	// T5: T1-T3
	0x0C,	// T6: T2, T3
	0x08	// T7: T3
};
static const uint8_t _cg_range_hires[_TIMINGS_HIRES] = {
	0x07,	// T0: T0-T2
	0x0E,	// T1: T1-T3
	0x0D,	// T2: T0, T2, T3
	0x0B	// T3: T0, T1, T3
};
// Figure 3.5 (p. 35): NBG0's vertical cell scroll read in T0-T1, NBG1's in T0-T2, both in the same bank and
// NBG0's first; one read a screen ("for one surface during 1 cycle").
static const uint8_t _vcs_range[_SCREENS_ZOOM] = { 0x03, 0x07 };

typedef enum _item_kind {
	_ITEM_PN,
	_ITEM_CG,
	_ITEM_VCS
} _item_kind_t;

typedef struct _item {
	_item_kind_t kind;
	uint8_t screen;
	uint32_t size;
	uint8_t span;
	uint8_t fixed;	// the first bank, or PLANE_BANKS_ANY
} _item_t;

// One search: the pieces, where they are, and the cycle patterns being filled.
typedef struct _search {
	const plane_banks_screens_t *screens;
	_item_t items[_ITEMS_MAX];
	uint8_t count;
	uint8_t first[_ITEMS_MAX];
	uint32_t used[PLANE_BANKS_BANKS];
	uint8_t held[PLANE_BANKS_BANKS];
	uint8_t marked;			// banks a piece is fixed in, the CPU banks' VRAMs, and the ones with bytes kept
	uint8_t start_banks;		// banks that hold a piece from their start, one bit a bank (#214, #1067)
	uint8_t pn_held;		// banks pattern names are in, one bit a bank (#341)
	bool fits;			// some placement of the data fits
	uint8_t timings;
	uint8_t cpu_vrams;		// banks whose VRAM the CPU accesses, one bit a bank (#1038)
	uint8_t pn_bank[PLANE_BANKS_SCREENS];
	uint8_t pn_banks[PLANE_BANKS_SCREENS];	// one bit a bank
	uint8_t cg_banks[PLANE_BANKS_SCREENS];	// one bit a bank
	uint8_t vcs_bank;
	uint8_t pn_at[PLANE_BANKS_SCREENS];	// the timings of each screen's pattern name reads, all its banks'
	uint8_t free[PLANE_BANKS_BANKS];
	uint8_t slots[PLANE_BANKS_BANKS][_TIMINGS_NORMAL];
} _search_t;

static int
_bits(unsigned int mask)
{
	int count = 0;

	for (; mask != 0; mask &= mask - 1) {
		count++;
	}
	return count;
}

static int
_step(uint8_t reduction)
{
	switch (reduction) {
	case _REDUCTION_X1:
		return 0;
	case _REDUCTION_HALF:
		return 1;
	case _REDUCTION_QUARTER:
		return 2;
	default:
		return -1;
	}
}

static uint8_t
_cg_range(bool hires, int t)
{
	return hires ? _cg_range_hires[t] : _cg_range_normal[t];
}

// The banks a piece of data takes, from the start of its first bank.
static uint8_t
_span(uint32_t size)
{
	return (size <= PLANE_BANKS_BANK_SIZE) ? 1 :
	    (uint8_t)((size + PLANE_BANKS_BANK_SIZE - 1) / PLANE_BANKS_BANK_SIZE);
}

// The screen whose characters screen n reads (#1057): n itself unless it says another's, which _fault() has passed.
static int
_cg_owner(const plane_banks_screens_t *screens, int n)
{
	const uint8_t shared = screens->nbg[n].cg_shared;

	return (shared == 0) ? n : (shared - 1);
}

// Whether screen n may read the characters it says (plane_banks.h): an earlier screen's, displayed, with characters of
// its own, in the same format. A bit map starts at a bank's start (Table 4.11, p. 97) and characters may not, so the
// two formats aren't one piece of data.
static bool
_cg_shareable(const plane_banks_screens_t *screens, int n)
{
	const int owner = _cg_owner(screens, n);

	return (owner == n) ? (screens->nbg[n].cg_shared == 0) :
	    ((owner < n) && screens->nbg[owner].on && (screens->nbg[owner].cg_shared == 0) &&
	    (screens->nbg[owner].bitmap == screens->nbg[n].bitmap));
}

// The bytes screen n's characters take: the most that it, or a screen that reads them too, reads from their start.
static uint32_t
_cg_bytes(const plane_banks_screens_t *screens, int n)
{
	uint32_t size = screens->nbg[n].cg_size;

	for (int m = n + 1; m < PLANE_BANKS_SCREENS; m++) {
		const plane_banks_screen_t *s = &screens->nbg[m];

		if (s->on && (_cg_owner(screens, m) == n) && (s->cg_size > size)) {
			size = s->cg_size;
		}
	}
	return size;
}

// Pattern name reads, character reads, the x1 character reads and whether Table 3.4 binds, for a screen
// _fault() has passed.
static void
_needs(const plane_banks_screen_t *s, uint8_t *pn, uint8_t *cg, uint8_t *cg1, bool *limited)
{
	int step = _step(s->reduction);

	*pn = s->bitmap ? 0 : _pn_reads[step];
	*cg = _cg_reads[s->colours][step];
	*cg1 = _cg_reads[s->colours][0];
	*limited = !s->bitmap && ((s->reduction > _REDUCTION_X1) || (*cg1 >= _CG_LIMITED_FROM));
}

static plane_banks_fail_t
_fail(plane_banks_lack_t lack, int which)
{
	plane_banks_fail_t fail = { lack, (uint8_t)which };

	return fail;
}

// NBG0 or NBG1 reduced up to 1/4 at 16 colours, or up to 1/2 at 256 (Table 5.2, p. 130).
static bool
_reduces_off(const plane_banks_screen_t *s)
{
	return ((s->colours == PLANE_BANKS_COLOURS_16) && (s->reduction == _REDUCTION_QUARTER)) ||
	    ((s->colours == PLANE_BANKS_COLOURS_256) && (s->reduction == _REDUCTION_HALF));
}

static bool
_colours_2048_32768(const plane_banks_screen_t *s)
{
	return (s->colours == PLANE_BANKS_COLOURS_2048) || (s->colours == PLANE_BANKS_COLOURS_32768);
}

// The bytes kept in a bank that has dbgio's data, at its end (dbgio.h): the program's count them or are fewer.
// They are more on a screen of 640 or 704 dots (#444).
static uint32_t
_kept_dbgio(uint32_t reserved)
{
	const uint32_t dbgio = dbgio_vdp2_default_size();

	return (reserved < dbgio) ? dbgio : reserved;
}

// The set with dbgio's screen in it (#345): NBG3 in VRAM-B1, where its data is in the bytes kept, so it takes
// none of the bank's room. The rest of the file plans and checks it as any other screen. False when the
// program asks for NBG3 too.
static bool
_with_dbgio(const plane_banks_screens_t *screens, plane_banks_screens_t *all)
{
	*all = *screens;
	if (!screens->dbgio) {
		return true;
	}
	if (screens->nbg[PLANE_BANKS_DBGIO_SCREEN].on) {
		return false;
	}
	all->nbg[PLANE_BANKS_DBGIO_SCREEN] = (plane_banks_screen_t){
		.on = true,
		.colours = PLANE_BANKS_COLOURS_16,
		.reduction = _REDUCTION_X1,
		.pn_bank = DBGIO_VDP2_DEFAULT_BANK,
		.cg_bank = DBGIO_VDP2_DEFAULT_BANK
	};
	all->reserved[DBGIO_VDP2_DEFAULT_BANK] = _kept_dbgio(screens->reserved[DBGIO_VDP2_DEFAULT_BANK]);
	return true;
}

// What the screens ask that no plan can give, the first fault in plane_banks.py's screen_faults order: the
// settings by screen, then, with none, the screens other screens take off the display.
static bool
_fault(const plane_banks_screens_t *screens, plane_banks_fail_t *fail)
{
	const plane_banks_screen_t *nbg = screens->nbg;

	for (int n = 0; n < PLANE_BANKS_SCREENS; n++) {
		const plane_banks_screen_t *s = &nbg[n];
		int step = _step(s->reduction);

		if (!s->on) {
			continue;
		}
		*fail = _fail(PLANE_BANKS_LACK_SETTING, n);
		// CHCTLA/CHCTLB (pp. 59-61)
		if ((s->colours >= PLANE_BANKS_COLOURS_COUNT) || ((_screen_colours[n] & _BIT(s->colours)) == 0) ||
		    (screens->hires && (s->colours == PLANE_BANKS_COLOURS_16770000))) {
			return true;
		}
		// CHCTLA (p. 59): only NBG0 and NBG1 have NxBMEN
		if (s->bitmap && (n >= _SCREENS_ZOOM)) {
			return true;
		}
		// ZMCTL (p. 129) and Table 3.3's columns (p. 34)
		if ((step < 0) || ((step > 0) && (n >= _SCREENS_ZOOM)) || (_cg_reads[s->colours][step] == 0)) {
			return true;
		}
		// p. 35: the vertical cell scroll is NBG0's and NBG1's, and the plan takes it for cells only
		if (s->vcs && ((n >= _SCREENS_ZOOM) || s->bitmap)) {
			return true;
		}
		if (!_cg_shareable(screens, n)) {
			return true;
		}
	}
	// p. 61: NBG0 at 2048 or 32,768 colours takes NBG2 off, at 16,770,000 NBG1 to NBG3, NBG1 at 2048 or
	// 32,768 NBG3. Table 5.2 (p. 130): NBG0 reduced up to 1/4 at 16 colours or up to 1/2 at 256 takes NBG2
	// off, NBG1 the same NBG3.
	const bool nbg0 = nbg[0].on;
	const bool nbg1 = nbg[1].on;
	const bool off[PLANE_BANKS_SCREENS] = {
		false,
		nbg0 && (nbg[0].colours == PLANE_BANKS_COLOURS_16770000),
		nbg0 && ((nbg[0].colours == PLANE_BANKS_COLOURS_16770000) || _colours_2048_32768(&nbg[0]) ||
		    _reduces_off(&nbg[0])),
		(nbg0 && (nbg[0].colours == PLANE_BANKS_COLOURS_16770000)) ||
		    (nbg1 && (_colours_2048_32768(&nbg[1]) || _reduces_off(&nbg[1])))
	};
	for (int m = 0; m < PLANE_BANKS_SCREENS; m++) {
		if (nbg[m].on && off[m]) {
			*fail = _fail(PLANE_BANKS_LACK_DISPLAY, m);
			return true;
		}
	}
	return false;
}

// The pieces the plan places, data spanning banks first (it breaks the banks' symmetry), then in the
// screens' order: each screen's pattern names, its characters unless they are another's (#1057), then the vertical
// cell scroll tables.
static void
_items(_search_t *search)
{
	const plane_banks_screens_t *screens = search->screens;
	bool vcs = false;

	search->count = 0;
	for (int n = 0; n < PLANE_BANKS_SCREENS; n++) {
		const plane_banks_screen_t *s = &screens->nbg[n];

		if (!s->on) {
			continue;
		}
		if (!s->bitmap) {
			search->items[search->count++] = (_item_t){ _ITEM_PN, (uint8_t)n, s->pn_size,
			    _span(s->pn_size), s->pn_bank };
		}
		if (_cg_owner(screens, n) == n) {
			const uint32_t size = _cg_bytes(screens, n);

			search->items[search->count++] = (_item_t){ _ITEM_CG, (uint8_t)n, size, _span(size), s->cg_bank };
		}
		vcs = vcs || s->vcs;
	}
	if (vcs) {
		search->items[search->count++] = (_item_t){ _ITEM_VCS, 0, screens->vcs_size,
		    _span(screens->vcs_size), screens->vcs_bank };
	}
	// A stable insertion sort, as Python's sort.
	for (int i = 1; i < search->count; i++) {
		_item_t item = search->items[i];
		int j = i - 1;

		for (; (j >= 0) && (search->items[j].span < item.span); j--) {
			search->items[j + 1] = search->items[j];
		}
		search->items[j + 1] = item;
	}
}

// The banks a piece takes from first, one bit a bank.
static uint8_t
_banks_mask(int first, uint8_t span)
{
	return (uint8_t)(((1U << span) - 1U) << first);
}

// Whether a cycle may read pattern names from these banks, one bit a bank: no bank with its rival.
static bool
_pn_allowed(unsigned int banks)
{
	return (banks & (banks >> _PN_RIVAL)) == 0;
}

// The pieces that take their banks from the start. A bit map's lead address is its map offset times 20000H (Table
// 4.11, p. 97): it starts at a bank's start, and one that goes on into the next banks takes each of them from its
// start too. So does any other piece that goes on into the next bank, whose addresses are one after another (#1067).
// No two of them share a bank, while the bytes after one in its last bank hold other data, as bytes like any other
// piece (#214).
static bool
_from_start(const plane_banks_screens_t *screens, const _item_t *item)
{
	return (item->span > 1) || ((item->kind == _ITEM_CG) && screens->nbg[item->screen].bitmap);
}

// Adds (sign 1) or takes away (-1) a piece's bytes in the banks from first.
static void
_use(_search_t *search, const _item_t *item, int first, int sign)
{
	uint32_t left = item->size;

	if (_from_start(search->screens, item)) {
		const uint8_t mask = _banks_mask(first, item->span);

		search->start_banks = (uint8_t)((sign > 0) ? (search->start_banks | mask) : (search->start_banks & ~mask));
	}

	for (int b = first; b < first + item->span; b++) {
		uint32_t part = (left < PLANE_BANKS_BANK_SIZE) ? left : PLANE_BANKS_BANK_SIZE;

		search->used[b] = (sign > 0) ? (search->used[b] + part) : (search->used[b] - part);
		search->held[b] = (uint8_t)(search->held[b] + sign);
		left -= part;
	}
}

// The bytes of bank b the screens' data may take: all but the ones the program keeps at its end (#179). A
// piece that goes on into the next bank takes its whole 20000H, so it fits only where nothing is kept.
static uint32_t
_room(const plane_banks_screens_t *screens, int b)
{
	return (screens->reserved[b] < PLANE_BANKS_BANK_SIZE) ? (PLANE_BANKS_BANK_SIZE - screens->reserved[b]) : 0;
}

static bool
_fits(const _search_t *search, const _item_t *item, int first)
{
	uint32_t left = item->size;

	if (_from_start(search->screens, item) && ((search->start_banks & _banks_mask(first, item->span)) != 0)) {
		return false;
	}

	for (int b = first; b < first + item->span; b++) {
		uint32_t part = (left < PLANE_BANKS_BANK_SIZE) ? left : PLANE_BANKS_BANK_SIZE;

		if (search->used[b] + part > _room(search->screens, b)) {
			return false;
		}
		left -= part;
	}
	return true;
}

static void
_slots_set(_search_t *search, int b, unsigned int mask, uint8_t cmd)
{
	for (int t = 0; t < search->timings; t++) {
		if ((mask & _BIT(t)) != 0) {
			search->slots[b][t] = cmd;
		}
	}
	search->free[b] = (uint8_t)((cmd == _CMD_NA) ? (search->free[b] | mask) : (search->free[b] & ~mask));
}

// The banks whose VRAM the CPU accesses, both halves of it, one bit a bank.
static uint8_t
_cpu_vrams(uint8_t cpu_banks)
{
	uint8_t banks = 0;

	for (int b = 0; b < PLANE_BANKS_BANKS; b++) {
		if ((cpu_banks & (_BIT(b) | _BIT(b ^ _OTHER_HALF))) != 0) {
			banks |= (uint8_t)_BIT(b);
		}
	}
	return banks;
}

// Whether the CPU keeps a timing in bank b's VRAM, free in both halves (_OTHER_HALF), once pick is read in b.
static bool
_cpu_left(const _search_t *search, int b, unsigned int pick)
{
	return ((search->cpu_vrams & _BIT(b)) == 0) ||
	    ((search->free[b] & search->free[b ^ _OTHER_HALF] & ~pick) != 0);
}

// Each bank on its own: its screens' character reads into its free timings, against Table 3.4 for the
// timings of each screen's pattern name reads.
static bool
_fill_cg(_search_t *search, int b, int n)
{
	if (b == PLANE_BANKS_BANKS) {
		return true;
	}
	if (n == PLANE_BANKS_SCREENS) {
		return _fill_cg(search, b + 1, 0);
	}
	if ((search->cg_banks[n] & _BIT(b)) == 0) {
		return _fill_cg(search, b, n + 1);
	}
	const plane_banks_screen_t *s = &search->screens->nbg[n];
	uint8_t pn, cg, cg1;
	bool limited;

	_needs(s, &pn, &cg, &cg1, &limited);
	for (unsigned int pick = 0; pick < _BIT(search->timings); pick++) {
		if (((pick & ~(unsigned int)search->free[b]) != 0) || (_bits(pick) != cg) ||
		    !_cpu_left(search, b, pick)) {
			continue;
		}
		bool ok = true;
		for (int t = 0; limited && (t < search->timings); t++) {
			if (((search->pn_at[n] & _BIT(t)) != 0) &&
			    (_bits(pick & _cg_range(search->screens->hires, t)) < cg1)) {
				ok = false;
			}
		}
		if (!ok) {
			continue;
		}
		_slots_set(search, b, pick, (uint8_t)(_CMD_CG + n));
		if (_fill_cg(search, b, n + 1)) {
			return true;
		}
		_slots_set(search, b, pick, _CMD_NA);
	}
	return false;
}

// The vertical cell scroll reads, in the tables' bank (Figure 3.5).
static bool
_fill_vcs(_search_t *search)
{
	const plane_banks_screen_t *nbg = search->screens->nbg;
	const bool use0 = nbg[0].on && nbg[0].vcs;
	const bool use1 = nbg[1].on && nbg[1].vcs;
	const int b = search->vcs_bank;

	if (!use0 && !use1) {
		return _fill_cg(search, 0, 0);
	}
	for (int t0 = 0; t0 < search->timings; t0++) {
		if (use0 && (((_vcs_range[0] & search->free[b] & _BIT(t0)) == 0))) {
			continue;
		}
		for (int t1 = 0; t1 < search->timings; t1++) {
			if (use1 && (((_vcs_range[1] & search->free[b] & _BIT(t1)) == 0) || (use0 && (t1 <= t0)))) {
				continue;
			}
			if (!_cpu_left(search, b, (use0 ? _BIT(t0) : 0) | (use1 ? _BIT(t1) : 0))) {
				if (!use1) {
					break;
				}
				continue;
			}
			if (use0) {
				_slots_set(search, b, _BIT(t0), _CMD_VCS + 0);
			}
			if (use1) {
				_slots_set(search, b, _BIT(t1), _CMD_VCS + 1);
			}
			if (_fill_cg(search, 0, 0)) {
				return true;
			}
			if (use0) {
				_slots_set(search, b, _BIT(t0), _CMD_NA);
			}
			if (use1) {
				_slots_set(search, b, _BIT(t1), _CMD_NA);
			}
			if (!use1) {
				break;
			}
		}
		if (!use0) {
			break;
		}
	}
	return false;
}

// The pattern name reads of each cell screen, in each bank its tables go through (Table 3.2's whole count
// there, as plane_banks_check asks), every choice of timings.
static bool
_fill_pn(_search_t *search, int n, int b)
{
	if (n == PLANE_BANKS_SCREENS) {
		return _fill_vcs(search);
	}
	if (b == PLANE_BANKS_BANKS) {
		return _fill_pn(search, n + 1, 0);
	}
	if ((search->pn_banks[n] & _BIT(b)) == 0) {
		return _fill_pn(search, n, b + 1);
	}
	const uint8_t before = search->pn_at[n];
	uint8_t pn, cg, cg1;
	bool limited;

	_needs(&search->screens->nbg[n], &pn, &cg, &cg1, &limited);
	for (unsigned int pick = 0; pick < _BIT(search->timings); pick++) {
		if (((pick & ~(unsigned int)search->free[b]) != 0) || (_bits(pick) != pn) ||
		    !_cpu_left(search, b, pick)) {
			continue;
		}
		_slots_set(search, b, pick, (uint8_t)(_CMD_PN + n));
		search->pn_at[n] = (uint8_t)(before | pick);
		if (_fill_pn(search, n, b + 1)) {
			return true;
		}
		_slots_set(search, b, pick, _CMD_NA);
	}
	search->pn_at[n] = before;
	return false;
}

// The cycle patterns for the placement in search->first, or false.
static bool
_fill(_search_t *search)
{
	const plane_banks_screens_t *screens = search->screens;
	int load[PLANE_BANKS_BANKS];

	search->timings = screens->hires ? _TIMINGS_HIRES : _TIMINGS_NORMAL;
	search->cpu_vrams = _cpu_vrams(screens->cpu_banks);
	memset(search->slots, _CMD_NA, sizeof(search->slots));
	memset(search->pn_at, 0, sizeof(search->pn_at));
	memset(search->pn_banks, 0, sizeof(search->pn_banks));
	memset(search->cg_banks, 0, sizeof(search->cg_banks));
	memset(search->pn_bank, PLANE_BANKS_NONE, sizeof(search->pn_bank));
	search->vcs_bank = PLANE_BANKS_NONE;
	for (int b = 0; b < PLANE_BANKS_BANKS; b++) {
		search->free[b] = (uint8_t)(_BIT(search->timings) - 1);
		load[b] = ((search->cpu_vrams & _BIT(b)) != 0) ? 1 : 0;
	}
	for (int i = 0; i < search->count; i++) {
		const _item_t *item = &search->items[i];

		if (item->kind == _ITEM_PN) {
			search->pn_bank[item->screen] = search->first[i];
			search->pn_banks[item->screen] = _banks_mask(search->first[i], item->span);
		} else if (item->kind == _ITEM_CG) {
			// Each screen that reads them, in the banks its own bytes go through (#1057).
			for (int n = item->screen; n < PLANE_BANKS_SCREENS; n++) {
				if (screens->nbg[n].on && (_cg_owner(screens, n) == item->screen)) {
					search->cg_banks[n] = _banks_mask(search->first[i], _span(screens->nbg[n].cg_size));
				}
			}
		} else {
			search->vcs_bank = search->first[i];
		}
	}
	// The data fits, but no cycle pattern can read these pattern names (Figure 3.3): the fault is the reads'.
	if (!_pn_allowed(search->pn_held)) {
		return false;
	}
	// How many reads each bank must hold, one more in both halves of a VRAM the CPU accesses: past its timings,
	// no fill can work.
	for (int n = 0; n < PLANE_BANKS_SCREENS; n++) {
		const plane_banks_screen_t *s = &screens->nbg[n];
		uint8_t pn, cg, cg1;
		bool limited;

		if (!s->on) {
			continue;
		}
		_needs(s, &pn, &cg, &cg1, &limited);
		for (int b = 0; b < PLANE_BANKS_BANKS; b++) {
			load[b] += ((search->pn_banks[n] & _BIT(b)) != 0) ? pn : 0;
			load[b] += ((search->cg_banks[n] & _BIT(b)) != 0) ? cg : 0;
		}
		if (s->vcs) {
			load[search->vcs_bank]++;
		}
	}
	for (int b = 0; b < PLANE_BANKS_BANKS; b++) {
		if (load[b] > search->timings) {
			return false;
		}
	}
	if (!_fill_pn(search, 0, 0)) {
		return false;
	}
	// The timings neither half reads (_OTHER_HALF), both looked at before either is given.
	uint8_t unread[PLANE_BANKS_BANKS];
	for (int b = 0; b < PLANE_BANKS_BANKS; b++) {
		unread[b] = search->free[b] & search->free[b ^ _OTHER_HALF];
	}
	for (int b = 0; b < PLANE_BANKS_BANKS; b++) {
		if ((screens->cpu_banks & _BIT(b)) != 0) {
			_slots_set(search, b, unread[b], _CMD_CPU);
		}
	}
	return true;
}

// A bank that holds nothing and that nothing marks.
static bool
_blank(const _search_t *search, int b)
{
	return (search->held[b] == 0) && ((search->marked & _BIT(b)) == 0);
}

// Every placement of the pieces that fits, banks that nothing tells apart tried once; stops at the first one
// _fill() can feed. Two blank banks are alike only while their rivals (_PN_RIVAL) are blank too: with pattern
// names in A0, B0 can take no others and B1 can.
static bool
_place(_search_t *search, int i)
{
	if (i == search->count) {
		search->fits = true;
		return _fill(search);
	}
	const _item_t *item = &search->items[i];
	bool tried_empty = false;
	int from = 0;
	int to = PLANE_BANKS_BANKS - item->span;

	if (item->fixed != PLANE_BANKS_ANY) {
		from = item->fixed;
		to = (item->fixed + item->span <= PLANE_BANKS_BANKS) ? item->fixed : (item->fixed - 1);
	}
	for (int first = from; first <= to; first++) {
		if ((item->span == 1) && (item->fixed == PLANE_BANKS_ANY) && _blank(search, first) &&
		    _blank(search, first ^ _PN_RIVAL)) {
			if (tried_empty) {
				continue;
			}
			tried_empty = true;
		}
		if (!_fits(search, item, first)) {
			continue;
		}
		const uint8_t pn_before = search->pn_held;

		if (item->kind == _ITEM_PN) {
			search->pn_held |= _banks_mask(first, item->span);
		}
		// Pattern names _fill() would refuse: the rest is placed only while nothing is known to fit, which
		// is what tells a lack of reads from a lack of space.
		if (_pn_allowed(search->pn_held) || !search->fits) {
			_use(search, item, first, 1);
			search->first[i] = (uint8_t)first;
			if (_place(search, i + 1)) {
				return true;
			}
			_use(search, item, first, -1);
		}
		search->pn_held = pn_before;
	}
	return false;
}

// A plan for the screens, which _fault() has passed: true with the plan filled, or false.
static bool
_plan_for(const plane_banks_screens_t *screens, plane_banks_plan_t *plan, bool *fits)
{
	_search_t search;

	memset(&search, 0, sizeof(search));
	search.screens = screens;
	_items(&search);
	// The half the CPU doesn't access is told apart too: the other's timing has to be free in it (#1038).
	search.marked = _cpu_vrams(screens->cpu_banks);
	for (int i = 0; i < search.count; i++) {
		if (search.items[i].fixed < PLANE_BANKS_BANKS) {
			search.marked |= (uint8_t)_BIT(search.items[i].fixed);
		}
	}
	// A bank with bytes kept holds less than the others: it is told apart too (#179).
	for (int b = 0; b < PLANE_BANKS_BANKS; b++) {
		if (screens->reserved[b] != 0) {
			search.marked |= (uint8_t)_BIT(b);
		}
	}
	bool found = _place(&search, 0);
	if (fits != NULL) {
		*fits = search.fits;
	}
	if (!found || (plan == NULL)) {
		return found;
	}
	memcpy(plan->pn_bank, search.pn_bank, sizeof(plan->pn_bank));
	plan->vcs_bank = search.vcs_bank;
	for (int n = 0; n < PLANE_BANKS_SCREENS; n++) {
		plan->cg_bank[n] = PLANE_BANKS_NONE;
		for (int b = PLANE_BANKS_BANKS - 1; b >= 0; b--) {
			if ((search.cg_banks[n] & _BIT(b)) != 0) {
				plan->cg_bank[n] = (uint8_t)b;
			}
		}
	}
	for (int b = 0; b < PLANE_BANKS_BANKS; b++) {
		uint32_t word = 0;

		for (int t = 0; t < _TIMINGS_NORMAL; t++) {
			word = (word << _CMD_BITS) | search.slots[b][t];
		}
		plan->cycp.pt[b].raw = word;
	}
	return true;
}

plane_banks_fail_t
plane_banks_work_out(const plane_banks_screens_t *asked_for, plane_banks_plan_t *plan)
{
	plane_banks_fail_t fail;
	plane_banks_screens_t all;
	const plane_banks_screens_t * const screens = &all;

	assert(asked_for != NULL);
	assert(plan != NULL);
	if (!_with_dbgio(asked_for, &all)) {
		return _fail(PLANE_BANKS_LACK_DBGIO, PLANE_BANKS_DBGIO_SCREEN);
	}
	if (_fault(screens, &fail)) {
		return fail;
	}
	if (_plan_for(screens, plan, NULL)) {
		return _fail(PLANE_BANKS_FED, 0);
	}
	// No plan: the first screen that can't be fed with the ones before it and no CPU access names it.
	for (int k = 0; k < PLANE_BANKS_SCREENS; k++) {
		plane_banks_screens_t sub = *screens;
		bool fits;

		if (!screens->nbg[k].on) {
			continue;
		}
		for (int m = k + 1; m < PLANE_BANKS_SCREENS; m++) {
			sub.nbg[m].on = false;
		}
		sub.cpu_banks = 0;
		if (!_plan_for(&sub, NULL, &fits)) {
			return _fail(fits ? PLANE_BANKS_LACK_READS : PLANE_BANKS_LACK_SPACE, k);
		}
	}
	// The screens are fed alone: the first CPU bank, added in bank order, that leaves no plan.
	plane_banks_screens_t asked = *screens;
	asked.cpu_banks = 0;
	for (int b = 0; b < PLANE_BANKS_BANKS; b++) {
		if ((screens->cpu_banks & _BIT(b)) == 0) {
			continue;
		}
		asked.cpu_banks |= (uint8_t)_BIT(b);
		if (!_plan_for(&asked, NULL, NULL)) {
			return _fail(PLANE_BANKS_LACK_CPU, b);
		}
	}
	// Not reached: with every screen and every CPU bank fed, the whole set has a plan.
	return _fail(PLANE_BANKS_LACK_READS, 0);
}

static uint8_t
_slot(const plane_banks_plan_t *plan, int b, int t)
{
	return (uint8_t)((plan->cycp.pt[b].raw >> (_WORD_BITS - (_CMD_BITS * (t + 1)))) & _CMD_MASK);
}

bool
plane_banks_check(const plane_banks_screens_t *asked_for, const plane_banks_plan_t *plan)
{
	_search_t search;
	plane_banks_fail_t fail;
	plane_banks_screens_t all;
	const plane_banks_screens_t * const screens = &all;
	uint32_t used[PLANE_BANKS_BANKS] = { 0 };
	uint8_t pn_banks[PLANE_BANKS_SCREENS] = { 0 };
	uint8_t cg_banks[PLANE_BANKS_SCREENS] = { 0 };
	uint8_t vcs_banks = 0;
	uint8_t start_banks = 0;

	assert(asked_for != NULL);
	assert(plan != NULL);
	if (!_with_dbgio(asked_for, &all)) {
		return false;
	}
	const int timings = screens->hires ? _TIMINGS_HIRES : _TIMINGS_NORMAL;

	if (_fault(screens, &fail)) {
		return false;
	}
	// Where each piece of data is, the bank fixed for it, and that each bank holds what is in it.
	memset(&search, 0, sizeof(search));
	search.screens = screens;
	_items(&search);
	for (int i = 0; i < search.count; i++) {
		const _item_t *item = &search.items[i];
		uint8_t first = (item->kind == _ITEM_PN) ? plan->pn_bank[item->screen] :
		    (item->kind == _ITEM_CG) ? plan->cg_bank[item->screen] : plan->vcs_bank;
		uint8_t banks = 0;
		uint32_t left = item->size;

		if ((first >= PLANE_BANKS_BANKS) || (first + item->span > PLANE_BANKS_BANKS) ||
		    ((item->fixed != PLANE_BANKS_ANY) && (first != item->fixed))) {
			return false;
		}
		for (int b = first; b < first + item->span; b++) {
			uint32_t part = (left < PLANE_BANKS_BANK_SIZE) ? left : PLANE_BANKS_BANK_SIZE;

			used[b] += part;
			left -= part;
			banks |= (uint8_t)_BIT(b);
		}
		// Two bit maps in one bank, or one and data that goes on into it: one would not start at the bank's
		// start (#214, #1067).
		if (_from_start(screens, item)) {
			if ((start_banks & banks) != 0) {
				return false;
			}
			start_banks |= banks;
		}
		if (item->kind == _ITEM_PN) {
			pn_banks[item->screen] = banks;
		} else if (item->kind == _ITEM_CG) {
			// The screens that read these characters say this bank too, and read the banks their own bytes go
			// through (#1057).
			for (int n = item->screen; n < PLANE_BANKS_SCREENS; n++) {
				if (!screens->nbg[n].on || (_cg_owner(screens, n) != item->screen)) {
					continue;
				}
				if (plan->cg_bank[n] != first) {
					return false;
				}
				cg_banks[n] = _banks_mask(first, _span(screens->nbg[n].cg_size));
			}
		} else {
			vcs_banks = banks;
		}
	}
	for (int b = 0; b < PLANE_BANKS_BANKS; b++) {
		if (used[b] > _room(screens, b)) {
			return false;
		}
	}
	// Every command: nothing past T3 in hi-res, no command 8H-BH, each read where its rule puts it.
	uint8_t pn_at[PLANE_BANKS_SCREENS][PLANE_BANKS_BANKS] = { { 0 } };
	uint8_t cg_at[PLANE_BANKS_SCREENS][PLANE_BANKS_BANKS] = { { 0 } };
	uint8_t vcs_at[_SCREENS_ZOOM][PLANE_BANKS_BANKS] = { { 0 } };
	uint8_t cpu = 0;
	uint8_t cpu_at[PLANE_BANKS_BANKS] = { 0 };
	uint8_t read_at[PLANE_BANKS_BANKS] = { 0 };
	uint8_t pn_read = 0;
	for (int b = 0; b < PLANE_BANKS_BANKS; b++) {
		for (int t = 0; t < _TIMINGS_NORMAL; t++) {
			uint8_t cmd = _slot(plan, b, t);

			if (((t >= timings) && (cmd != _CMD_NA)) ||
			    ((cmd >= _CMD_ILLEGAL_FIRST) && (cmd <= _CMD_ILLEGAL_LAST))) {
				return false;
			}
			if (cmd < _CMD_CG) {
				pn_at[cmd - _CMD_PN][b] |= (uint8_t)_BIT(t);
				pn_read |= (uint8_t)_BIT(b);
			} else if (cmd < _CMD_ILLEGAL_FIRST) {
				cg_at[cmd - _CMD_CG][b] |= (uint8_t)_BIT(t);
			} else if (cmd < _CMD_CPU) {
				vcs_at[cmd - _CMD_VCS][b] |= (uint8_t)_BIT(t);
			} else if (cmd == _CMD_CPU) {
				cpu |= (uint8_t)_BIT(b);
				cpu_at[b] |= (uint8_t)_BIT(t);
			}
			if (cmd < _CMD_CPU) {
				read_at[b] |= (uint8_t)_BIT(t);
			}
		}
	}
	// No read at a timing the other half gives the CPU (_OTHER_HALF, #1038).
	for (int b = 0; b < PLANE_BANKS_BANKS; b++) {
		if ((cpu_at[b] & read_at[b ^ _OTHER_HALF]) != 0) {
			return false;
		}
	}
	// Figure 3.3 (p. 33): the banks those pattern name reads are in.
	if (!_pn_allowed(pn_read)) {
		return false;
	}
	int vcs_timing[_SCREENS_ZOOM] = { -1, -1 };
	for (int n = 0; n < PLANE_BANKS_SCREENS; n++) {
		const plane_banks_screen_t *s = &screens->nbg[n];
		uint8_t pn = 0, cg = 0, cg1 = 0;
		bool limited = false;
		int vcs_reads = 0;

		if (s->on) {
			_needs(s, &pn, &cg, &cg1, &limited);
		}
		// Tables 3.2 and 3.3: the access number has to match the number given by
		// conditions (p. 33), in each bank that holds the data and nowhere else.
		for (int b = 0; b < PLANE_BANKS_BANKS; b++) {
			int want_pn = (s->on && ((pn_banks[n] & _BIT(b)) != 0)) ? pn : 0;
			int want_cg = (s->on && ((cg_banks[n] & _BIT(b)) != 0)) ? cg : 0;

			if ((_bits(pn_at[n][b]) != want_pn) || (_bits(cg_at[n][b]) != want_cg)) {
				return false;
			}
			if (n < _SCREENS_ZOOM) {
				vcs_reads += _bits(vcs_at[n][b]);
			}
		}
		// Table 3.4: each pattern name read's range holds cg1 of the character reads of each bank.
		for (int b = 0; limited && (b < PLANE_BANKS_BANKS); b++) {
			for (int t = 0; t < timings; t++) {
				if (((pn_at[n][b] & _BIT(t)) == 0)) {
					continue;
				}
				for (int c = 0; c < PLANE_BANKS_BANKS; c++) {
					if (((cg_banks[n] & _BIT(c)) != 0) &&
					    (_bits(cg_at[n][c] & _cg_range(screens->hires, t)) < cg1)) {
						return false;
					}
				}
			}
		}
		if (n >= _SCREENS_ZOOM) {
			continue;
		}
		// Figure 3.5: one read in the tables' bank, in its screen's timings.
		if (!(s->on && s->vcs)) {
			if (vcs_reads != 0) {
				return false;
			}
			continue;
		}
		for (int b = 0; b < PLANE_BANKS_BANKS; b++) {
			if (vcs_at[n][b] == 0) {
				continue;
			}
			if ((vcs_reads != 1) || ((vcs_banks & _BIT(b)) == 0) || ((vcs_at[n][b] & _vcs_range[n]) == 0)) {
				return false;
			}
			for (int t = 0; t < timings; t++) {
				if ((vcs_at[n][b] & _BIT(t)) != 0) {
					vcs_timing[n] = t;
				}
			}
		}
		if (vcs_timing[n] < 0) {
			return false;
		}
	}
	if ((vcs_timing[0] >= 0) && (vcs_timing[1] >= 0) && (vcs_timing[0] >= vcs_timing[1])) {
		return false;
	}
	// p. 35: the CPU reads or writes VRAM during the display only in the timings set for it, and the plan
	// gives them to the CPU banks and to no other.
	return cpu == screens->cpu_banks;
}

plane_banks_fail_t
plane_banks_set(const plane_banks_screens_t *screens, plane_banks_plan_t *plan)
{
	plane_banks_fail_t fail = plane_banks_work_out(screens, plan);
	const bool started = dbgio_vdp2_default_started();

	if (screens->dbgio != started) {
		assert(!started || !"plane_banks: dbgio is started on NBG3, and the set doesn't say so (plane_banks_screens_t.dbgio)");
		assert(started || !"plane_banks: the set says dbgio is started on NBG3, and it is not (plane_banks_screens_t.dbgio)");
		return _fail(PLANE_BANKS_LACK_DBGIO, PLANE_BANKS_DBGIO_SCREEN);
	}
	if (fail.lack == PLANE_BANKS_FED) {
		vdp2_vram_cycp_set(&plan->cycp);
		return fail;
	}
	assert((fail.lack != PLANE_BANKS_LACK_DBGIO) || !"plane_banks: NBG3 is asked for, and it is dbgio's while dbgio is started");
	assert((fail.lack != PLANE_BANKS_LACK_DISPLAY) || (fail.which != 3) || !screens->dbgio || !"plane_banks: NBG3, dbgio's text, is taken off the display by NBG0 or NBG1");
	assert((fail.lack != PLANE_BANKS_LACK_READS) || (fail.which != 3) || !screens->dbgio || !"plane_banks: NBG3, dbgio's text, has no timings its reads may take in VRAM-B1 (pattern names in VRAM-A1, Figure 3.3, or no two timings free)");
	assert((fail.lack != PLANE_BANKS_LACK_SETTING) || (fail.which != 0) || !"plane_banks: NBG0 asks a setting its registers can't name, or shares characters it can't (cg_shared)");
	assert((fail.lack != PLANE_BANKS_LACK_SETTING) || (fail.which != 1) || !"plane_banks: NBG1 asks a setting its registers can't name, or shares characters it can't (cg_shared)");
	assert((fail.lack != PLANE_BANKS_LACK_SETTING) || (fail.which != 2) || !"plane_banks: NBG2 asks a setting its registers can't name, or shares characters it can't (cg_shared)");
	assert((fail.lack != PLANE_BANKS_LACK_SETTING) || (fail.which != 3) || !"plane_banks: NBG3 asks a setting its registers can't name, or shares characters it can't (cg_shared)");
	assert((fail.lack != PLANE_BANKS_LACK_DISPLAY) || (fail.which != 1) || !"plane_banks: NBG1 is taken off the display by NBG0");
	assert((fail.lack != PLANE_BANKS_LACK_DISPLAY) || (fail.which != 2) || !"plane_banks: NBG2 is taken off the display by NBG0");
	assert((fail.lack != PLANE_BANKS_LACK_DISPLAY) || (fail.which != 3) || !"plane_banks: NBG3 is taken off the display by NBG0 or NBG1");
	assert((fail.lack != PLANE_BANKS_LACK_SPACE) || (fail.which != 0) || !"plane_banks: NBG0's data fits in no bank");
	assert((fail.lack != PLANE_BANKS_LACK_SPACE) || (fail.which != 1) || !"plane_banks: NBG1's data fits in no bank");
	assert((fail.lack != PLANE_BANKS_LACK_SPACE) || (fail.which != 2) || !"plane_banks: NBG2's data fits in no bank");
	assert((fail.lack != PLANE_BANKS_LACK_SPACE) || (fail.which != 3) || !"plane_banks: NBG3's data fits in no bank");
	assert((fail.lack != PLANE_BANKS_LACK_READS) || (fail.which != 0) || !"plane_banks: NBG0 has no timings its reads may take (Tables 3.2-3.4, Figures 3.3 and 3.5)");
	assert((fail.lack != PLANE_BANKS_LACK_READS) || (fail.which != 1) || !"plane_banks: NBG1 has no timings its reads may take (Tables 3.2-3.4, Figures 3.3 and 3.5)");
	assert((fail.lack != PLANE_BANKS_LACK_READS) || (fail.which != 2) || !"plane_banks: NBG2 has no timings its reads may take (Tables 3.2-3.4, Figures 3.3 and 3.5)");
	assert((fail.lack != PLANE_BANKS_LACK_READS) || (fail.which != 3) || !"plane_banks: NBG3 has no timings its reads may take (Tables 3.2-3.4, Figures 3.3 and 3.5)");
	assert((fail.lack != PLANE_BANKS_LACK_CPU) || (fail.which != 0) || !"plane_banks: VRAM-A0 has no timing left for the CPU, free in both halves of its VRAM");
	assert((fail.lack != PLANE_BANKS_LACK_CPU) || (fail.which != 1) || !"plane_banks: VRAM-A1 has no timing left for the CPU, free in both halves of its VRAM");
	assert((fail.lack != PLANE_BANKS_LACK_CPU) || (fail.which != 2) || !"plane_banks: VRAM-B0 has no timing left for the CPU, free in both halves of its VRAM");
	assert((fail.lack != PLANE_BANKS_LACK_CPU) || (fail.which != 3) || !"plane_banks: VRAM-B1 has no timing left for the CPU, free in both halves of its VRAM");
	return fail;
}

uint32_t
plane_banks_kept(uint8_t bank, uint32_t reserved)
{
	// A program that keeps dbgio's bytes of a narrow screen, as the layer's default config does, for a dbgio
	// started after its planes, keeps the ones of a wide screen on one (#444): dbgio moves nothing then.
	const bool dbgio = dbgio_vdp2_default_started() || (reserved == DBGIO_VDP2_DEFAULT_SIZE);

	return ((bank == DBGIO_VDP2_DEFAULT_BANK) && dbgio) ? _kept_dbgio(reserved) : reserved;
}
