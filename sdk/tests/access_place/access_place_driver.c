/**
 *    Name:         access_place_driver.c
 *    Description:  Janus's placement of the cycle patterns (vdp2_access_place, #616) on every case of slScrAutoDisp's
 *                  records, each pattern checked against vdp2/access.h's limits; built and run by
 *                  sdk/tests/access_place.py, which writes the cases (access_place_cases.h)
 *    Version:      0.3.0
 *    Created:      09-12-2026
 *    Modified:     25-12-2026 (0.3.0: no CPU timing where the other half of a split VRAM reads, #1039);
 *                  22-12-2026 (0.2.0: no pattern for a color count a reduction doesn't allow or a hidden screen, #673);
 *                  09-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Each case sets TVMD, RAMCTL, CHCTLA, CHCTLB and ZMCTL in Janus's copy of the registers, the eight cycle pattern
 *    registers to a word no pattern has, and calls vdp2_access_place. What the case says of the screens (on, bit map,
 *    color count, reduction, the timings and which VRAMs are split) is the script's reading of the registers by
 *    ST-058-R2's bits, not Janus's. A placed pattern must keep these limits (ST-058-R2 3.2, as access.h gives them):
 *
 *    - no reserved access command (8 to B, Table 3.5);
 *    - a read only in a register the VDP2 reads: CYCA0 and CYCB0, and CYCA1 or CYCB1 when its VRAM is split (p. 33);
 *    - a read only in the timings the resolution has (Figure 3.3);
 *    - only the reads of the screens that are on, and no vertical cell scroll read;
 *    - each screen that is on exactly its pattern name reads (Table 3.2, none for a bit map) and character reads
 *      (Table 3.3), counted over the registers the VDP2 reads;
 *    - each character read of a cell screen in a timing Table 3.4 allows after one of its screen's pattern name reads;
 *    - in a split VRAM, no CPU timing (E) in one half where the other half reads: on the console the CPU takes that
 *      read and the screen isn't displayed (docs/decisions.md, #348). There the timing has no access (F), and every
 *      other timing without a read is the CPU's, vdp2_access_place's fill.
 *
 *    A case whose screens the VDP2 wouldn't show as set, a color count their reduction doesn't allow (p. 129) or a
 *    screen another's reduction hides (Table 5.2, p. 130), read here apart from access.h's functions, must have no
 *    pattern. A case without a pattern must leave the cycle pattern registers as they were. It prints a line for each limit a
 *    pattern breaks ("BAD"), then how many cases were placed and how many have no pattern, by why.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include <vdp2/access.h>
#include <vdp2/map.h>

#include "vdp-internal.h"

/* A word no pattern has: a reserved command (5 and A) in every timing. */
#define CANARY		0x5A5A
#define CYC_WORDS	8
#define READ_LAST	0x7	/* codes 0 to 7: the NBGs' pattern name and character reads */
#define RESERVED_FIRST	0x8	/* codes 8 to B: reserved (Table 3.5) */
#define RESERVED_LAST	0xB
#define NBG_MASK	0x3
#define BAD_SHOWN	40
#define WORDS_PER_HALF	2	/* a register's L and U words */
#define NONE_BY_COUNT	1
#define NONE_BY_TABLE	2
#define NONE_BY_REDUCTION	3
#define NONE_KINDS	4

typedef struct {
	bool on;
	bool bitmap;
	uint8_t chcn;
	uint8_t reduction;
} ref_screen_t;

typedef struct {
	const char *where;
	uint16_t tvmd;
	uint16_t ramctl;
	uint16_t chctla;
	uint16_t chctlb;
	uint16_t zmctl;
	uint32_t screens;
	uint32_t timings;
	bool split[VDP2_ACCESS_VRAM_COUNT];
	ref_screen_t screen[VDP2_ACCESS_NBG_COUNT];
} access_case_t;

#include "access_place_cases.h"

/* What sdk/tests/vdp2's host stubs need of a test: Janus's state, the register block (scu/map.h) and assert's end. */
struct state_vdp2 __state_vdp2;
uint64_t vdp2_test_ioregs[VDP2_TEST_IOREGS_WORDS];

void
vdp2_test_assert_failed(const char *file, int line, const char *expression)
{
	fprintf(stderr, "%s:%d: assert failed: %s\n", file, line, expression);
	exit(2);
}

/* Nothing here writes VDP2 VRAM: a write would be a fault of the placement's. */
void
vdp2_test_bus_write16(uint32_t address, uint16_t value)
{
	fprintf(stderr, "a write to VDP2 VRAM at %08lX (%04X)\n", (unsigned long)address, value);
	exit(2);
}

static const uint32_t cyc[CYC_WORDS] = { CYCA0L, CYCA0U, CYCA1L, CYCA1U, CYCB0L, CYCB0U, CYCB1L, CYCB1U };
static uint32_t bad = 0;

static void
report(const access_case_t *c, const char *what, uint32_t half, uint32_t t)
{
	if (bad < BAD_SHOWN) {
		printf("BAD %s (screens %02lX): %s, register %lu, T%lu\n", c->where, (unsigned long)c->screens, what,
		    (unsigned long)half, (unsigned long)t);
	}
	bad++;
}

static bool
read_code(uint8_t code)
{
	return code <= READ_LAST;
}

/* The timings without a read: F in a split VRAM's half where the other half reads, E everywhere else. */
static void
check_fill(const access_case_t *c, uint8_t codes[VDP2_ACCESS_HALVES][VDP2_ACCESS_TIMINGS])
{
	for (uint32_t h = 0; h < VDP2_ACCESS_HALVES; h++) {
		/* The halves of a VRAM are A0 and A1, B0 and B1: the other one's number has the lowest bit changed. */
		const uint32_t other = h ^ 1;
		const bool split = c->split[h / VDP2_ACCESS_HALVES_PER_VRAM];

		for (uint32_t t = 0; t < VDP2_ACCESS_TIMINGS; t++) {
			const bool other_reads = split && read_code(codes[other][t]);

			if ((codes[h][t] == VDP2_VRAM_CYCP_CPU_RW) && other_reads) {
				report(c, "a CPU timing where the VRAM's other half reads", h, t);
			}
			if ((codes[h][t] == VDP2_VRAM_CYCP_NO_ACCESS) && !other_reads) {
				report(c, "a timing no read keeps from the CPU without access", h, t);
			}
		}
	}
}

static void
check(const access_case_t *c, uint8_t codes[VDP2_ACCESS_HALVES][VDP2_ACCESS_TIMINGS])
{
	const bool hires = (c->timings == VDP2_ACCESS_TIMINGS_HIRES);
	bool read[VDP2_ACCESS_HALVES];
	uint32_t pnd[VDP2_ACCESS_NBG_COUNT] = { 0 };
	uint32_t cpd[VDP2_ACCESS_NBG_COUNT] = { 0 };

	for (uint32_t v = 0; v < VDP2_ACCESS_VRAM_COUNT; v++) {
		read[v * VDP2_ACCESS_HALVES_PER_VRAM] = true;
		read[(v * VDP2_ACCESS_HALVES_PER_VRAM) + 1] = c->split[v];
	}

	for (uint32_t h = 0; h < VDP2_ACCESS_HALVES; h++) {
		for (uint32_t t = 0; t < VDP2_ACCESS_TIMINGS; t++) {
			const uint8_t code = codes[h][t];

			if ((code >= RESERVED_FIRST) && (code <= RESERVED_LAST)) {
				report(c, "a reserved access command", h, t);
				continue;
			}
			if ((code == VDP2_VRAM_CYCP_VCSTDR_NBG0) || (code == VDP2_VRAM_CYCP_VCSTDR_NBG1)) {
				report(c, "a vertical cell scroll read", h, t);
				continue;
			}
			if (!read_code(code)) {
				continue;
			}
			if (!read[h]) {
				report(c, "a read in a register the VDP2 doesn't read", h, t);
				continue;
			}
			if (t >= c->timings) {
				report(c, "a read past the resolution's timings", h, t);
				continue;
			}

			const uint32_t nbg = code & NBG_MASK;

			if (!c->screen[nbg].on) {
				report(c, "a read of a screen that is off", h, t);
				continue;
			}
			if (code == VDP2_VRAM_CYCP_PNDR(nbg)) {
				pnd[nbg]++;
				continue;
			}
			cpd[nbg]++;
			if (c->screen[nbg].bitmap) {
				continue;
			}

			/* Table 3.4: after one of the screen's pattern name reads, in any register the VDP2 reads. */
			bool allowed = false;

			for (uint32_t ph = 0; ph < VDP2_ACCESS_HALVES; ph++) {
				for (uint32_t p = 0; p < c->timings; p++) {
					if (read[ph] && (codes[ph][p] == VDP2_VRAM_CYCP_PNDR(nbg)) &&
					    ((vdp2_access_cpd_timings(p, hires) & (1UL << t)) != 0)) {
						allowed = true;
					}
				}
			}
			if (!allowed) {
				report(c, "a character read where Table 3.4 allows none after its pattern name reads", h, t);
			}
		}
	}

	for (uint32_t nbg = 0; nbg < VDP2_ACCESS_NBG_COUNT; nbg++) {
		const ref_screen_t * const s = &c->screen[nbg];

		if (!s->on) {
			continue;
		}
		if (pnd[nbg] != (s->bitmap ? 0 : vdp2_access_pnd_reads(s->reduction))) {
			report(c, "a screen's pattern name reads not Table 3.2's", nbg, 0);
		}
		if (cpd[nbg] != vdp2_access_cpd_reads(s->chcn, s->reduction)) {
			report(c, "a screen's character reads not Table 3.3's", nbg, 0);
		}
	}
}

/* Whether the VDP2 wouldn't show a case's screens as set: the reductions' color counts (p. 129: up to 1/2, 16 or
 * 256 colors; up to 1/4, 16) and Table 5.2's hidden screens (p. 130: NBG0 up to 1/4, or 1/2 at 256 colors, hides
 * NBG2; NBG1 NBG3). */
static bool
refused(const access_case_t *c)
{
	for (uint32_t nbg = 0; nbg < VDP2_ACCESS_NBG_COUNT; nbg++) {
		const ref_screen_t * const s = &c->screen[nbg];

		if (!s->on || (s->reduction == VDP2_ACCESS_REDUCTION_NONE)) {
			continue;
		}
		if ((s->chcn != VDP2_ACCESS_CHCN_16) &&
		    ((s->reduction == VDP2_ACCESS_REDUCTION_QUARTER) || (s->chcn != VDP2_ACCESS_CHCN_256))) {
			return true;
		}
		/* Only NBG0 and NBG1 have a reduction: NBG0 takes NBG2, NBG1 NBG3. */
		if (((s->reduction == VDP2_ACCESS_REDUCTION_QUARTER) || (s->chcn == VDP2_ACCESS_CHCN_256)) &&
		    c->screen[nbg + 2].on) {
			return true;
		}
	}

	return false;
}

/* Why a case has no pattern: a reserved color count or more reads than timings in a VRAM (1), none in the timings
 * Table 3.4 leaves (2), or screens the VDP2 wouldn't show (3). */
static uint32_t
why_none(const access_case_t *c)
{
	if (refused(c)) {
		return NONE_BY_REDUCTION;
	}
	for (uint32_t v = 0; v < VDP2_ACCESS_VRAM_COUNT; v++) {
		const uint32_t first = (v == VDP2_ACCESS_VRAM_A) ? VDP2_ACCESS_FIRST_NBG_A : VDP2_ACCESS_FIRST_NBG_B;
		uint32_t reads = 0;

		for (uint32_t nbg = first; nbg < first + VDP2_ACCESS_NBG_PER_VRAM; nbg++) {
			const ref_screen_t * const s = &c->screen[nbg];

			if (!s->on) {
				continue;
			}
			if (s->chcn >= VDP2_ACCESS_CHCN_COUNT) {
				return NONE_BY_COUNT;
			}
			reads += (s->bitmap ? 0 : vdp2_access_pnd_reads(s->reduction)) +
			    vdp2_access_cpd_reads(s->chcn, s->reduction);
		}
		if (reads > c->timings) {
			return NONE_BY_COUNT;
		}
	}

	return NONE_BY_TABLE;
}

int
main(void)
{
	const uint32_t count = sizeof(cases) / sizeof(cases[0]);
	uint32_t placed = 0;
	uint32_t none[NONE_KINDS] = { 0 };

	for (uint32_t i = 0; i < count; i++) {
		const access_case_t * const c = &cases[i];
		uint8_t codes[VDP2_ACCESS_HALVES][VDP2_ACCESS_TIMINGS];

		vdp2_regs_word_set(TVMD, c->tvmd);
		vdp2_regs_word_set(RAMCTL, c->ramctl);
		vdp2_regs_word_set(CHCTLA, c->chctla);
		vdp2_regs_word_set(CHCTLB, c->chctlb);
		vdp2_regs_word_set(ZMCTL, c->zmctl);
		for (uint32_t w = 0; w < CYC_WORDS; w++) {
			vdp2_regs_word_set(cyc[w], CANARY);
		}

		const bool ok = vdp2_access_place(c->screens);

		if (!ok) {
			for (uint32_t w = 0; w < CYC_WORDS; w++) {
				if (vdp2_regs_word_get(cyc[w]) != CANARY) {
					report(c, "a register written without a pattern", w / WORDS_PER_HALF, 0);
				}
			}
			none[why_none(c)]++;
			continue;
		}

		placed++;
		if (refused(c)) {
			report(c, "a pattern for screens the VDP2 wouldn't show as set", 0, 0);
		}
		for (uint32_t w = 0; w < CYC_WORDS; w++) {
			const uint16_t word = vdp2_regs_word_get(cyc[w]);

			for (uint32_t k = 0; k < VDP2_ACCESS_TIMINGS_PER_REG; k++) {
				const uint32_t shift = (VDP2_ACCESS_TIMINGS_PER_REG - 1 - k) * VDP2_ACCESS_CODE_BITS;

				codes[w / WORDS_PER_HALF][((w % WORDS_PER_HALF) * VDP2_ACCESS_TIMINGS_PER_REG) + k] =
				    (uint8_t)((word >> shift) & VDP2_ACCESS_CODE_MASK);
			}
		}
		check(c, codes);
		check_fill(c, codes);
	}

	printf("CASES %lu PLACED %lu NONE %lu %lu %lu BAD %lu\n", (unsigned long)count, (unsigned long)placed,
	    (unsigned long)none[NONE_BY_COUNT], (unsigned long)none[NONE_BY_TABLE],
	    (unsigned long)none[NONE_BY_REDUCTION], (unsigned long)bad);

	return (bad == 0) ? 0 : 1;
}
