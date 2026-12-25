/**
 *    Name:         dbgio_reads_driver.c
 *    Description:  Where dbgio's VDP2 device puts its two reads beside a program's cycle patterns (#1039), on the PC:
 *                  built and run by sdk/tests/dbgio_reads.py, which takes the device's own functions out of
 *                  libjanus/kernel/dbgio/devices/vdp2.c (dbgio_reads.inc)
 *    Version:      0.1.0
 *    Created:      25-12-2026
 *    Modified:     25-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Each case is what the program left in VRAM-B1's and VRAM-B0's eight timings: in B1 no access, or something of the
 *    program's (a read or the CPU's, by turns); in B0 no access, a read of NBG0's or the CPU's. Every combination
 *    (256 by 6,561) in each of four states: eight timings a cycle, four (hi-res), VRAM-B in one piece, and B0 as RBG0's.
 *    What must come out is written here as sets of timings, apart from the device's code:
 *
 *    - a read can go where B1 has no access, in the timings the TV mode has (ST-058-R2 p. 31), and not where B0 gives
 *      the timing to the CPU: on the console the CPU takes B1's read there and the screen isn't displayed
 *      (docs/decisions.md, #348). It takes nothing with VRAM-B in one piece (RAMCTL's VRBMD, p. 45) or with B0 RBG0's,
 *      whose cycle pattern the VDP2 ignores (p. 149);
 *    - the pattern names go in T7 and the characters in T3 when both can, else in the first two that can, in that
 *      order, and nothing else of the four cycle patterns changes;
 *    - with fewer than two, dbgio stops with the fault of the timings and writes nothing.
 *
 *    Then the flush's check: dbgio started with nothing beside it, and the program writes B0 after. The reads stay
 *    where they are, unless B0 gives the CPU one of their timings: they move as above, or the check stops. dbgio closed
 *    after it leaves no read.
 *
 *    It prints a line for each case that breaks a rule ("BAD"), then the counts.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <cpu/dmac.h>

#include <vdp2/map.h>
#include <vdp2/scrn.h>
#include <vdp2/vram.h>

#include "vdp-internal.h"

#include "dbgio_reads.inc"

/* What sdk/tests/vdp2's host stubs need of a test: Janus's state and the register block (scu/map.h). */
struct state_vdp2 __state_vdp2;
uint64_t vdp2_test_ioregs[VDP2_TEST_IOREGS_WORDS];

#define TIMINGS		8
#define ALL_TIMINGS	0xFFU
#define HIRES_TIMINGS	0x0FU	/* T0 to T3 */
#define ALONE_TIMINGS	0x88U	/* T7 and T3, where dbgio's reads go when both are free */
#define B0_KINDS	3	/* no access, a read, the CPU's */
#define B0_CASES	6561	/* B0_KINDS to the 8th */
#define B1_CASES	256
#define BANK_B0		2
#define BANK_B1		3
#define NONE		0xFU
#define CPU		0xEU
#define NBG0_CG		0x4U
#define NBG1_CG		0x5U
#define NBG3_PN		0x3U
#define NBG3_CG		0x7U
#define NO_READS	0xFFFFFFFFUL
#define TVMD_HIRES	2	/* HRESO 010B, 640 dots (p. 16) */
#define RAMCTL_SPLIT	0x0300	/* VRBMD and VRAMD (p. 45) */
#define RAMCTL_WHOLE_B	0x0100	/* VRAMD alone */
#define RAMCTL_B0_RBG0	0x0320	/* and B0's RDBS 10B, RBG0's pattern names (p. 149) */
#define BGON_RBG0	0x0010
#define BAD_SHOWN	20

typedef struct {
	const char *name;
	uint16_t tvmd;
	uint16_t ramctl;
	uint16_t bgon;
	uint32_t timings;	/* the TV mode's, a bit each */
	bool cpu_takes;		/* whether B0's CPU timings take B1's reads */
} state_t;

static const state_t states[] = {
	{ "eight timings", 0, RAMCTL_SPLIT, 0, ALL_TIMINGS, true },
	{ "hi-res", TVMD_HIRES, RAMCTL_SPLIT, 0, HIRES_TIMINGS, true },
	{ "VRAM-B in one piece", 0, RAMCTL_WHOLE_B, 0, ALL_TIMINGS, false },
	{ "B0 RBG0's", 0, RAMCTL_B0_RBG0, BGON_RBG0, ALL_TIMINGS, false }
};
#define STATES		(sizeof(states) / sizeof(states[0]))

/* What the device's first failed assert of a call says, or NULL. */
static const char *said;
static uint32_t bad;

/* The device's assert says why and doesn't stop here: past it the device goes on as a Janus without asserts does, which
 * must write nothing (dbgio.h). */
void
vdp2_test_assert_failed(const char *file, int line, const char *expression)
{
	(void)file;
	(void)line;
	if (said == NULL) {
		said = expression;
	}
}

/* Nothing here writes VDP2 VRAM. */
void
vdp2_test_bus_write16(uint32_t address, uint16_t value)
{
	fprintf(stderr, "a write to VDP2 VRAM at %08lX (%04X)\n", (unsigned long)address, value);
	exit(2);
}

/* Nor clears it: vdp2_vram.c's start is built with the rest and not called. */
void
cpu_dmac_memset(cpu_dmac_channel_t ch, void *dst, uint32_t value, size_t len)
{
	(void)ch;
	(void)dst;
	(void)value;
	fprintf(stderr, "a clear of %lu bytes\n", (unsigned long)len);
	exit(2);
}

static uint32_t
shift_of(uint32_t t)
{
	return 4 * (TIMINGS - 1 - t);
}

/* The two timings of dbgio's reads among the ones they can take: the pattern names' and the characters'. */
static bool
wanted(uint32_t can, uint32_t *pn, uint32_t *cg)
{
	if ((can & ALONE_TIMINGS) == ALONE_TIMINGS) {
		*pn = 7;
		*cg = 3;
		return true;
	}

	uint32_t found = 0;

	for (uint32_t t = 0; t < TIMINGS; t++) {
		if ((can & (1U << t)) == 0) {
			continue;
		}
		if (found == 0) {
			*pn = t;
		} else if (found == 1) {
			*cg = t;
		}
		found++;
	}

	return found >= 2;
}

static uint32_t
with_reads(uint32_t b1, uint32_t pn, uint32_t cg)
{
	b1 &= ~((0xFU << shift_of(pn)) | (0xFU << shift_of(cg)));

	return b1 | (NBG3_PN << shift_of(pn)) | (NBG3_CG << shift_of(cg));
}

static void
judge(const char *when, const state_t *s, uint32_t b0, uint32_t b1, bool ran, bool fits, uint32_t want)
{
	const uint32_t * const cyc = (const uint32_t *)__state_vdp2.shadow_regs.cyc;
	const uint32_t got = cyc[BANK_B1];
	const bool rest = (cyc[0] == NO_READS) && (cyc[1] == NO_READS) && (cyc[BANK_B0] == b0);
	const bool timings_said = (said != NULL) && (strstr(said, "has no two timings free") != NULL);

	if ((ran == fits) && (got == want) && rest && (ran || timings_said)) {
		return;
	}
	if (bad++ < BAD_SHOWN) {
		printf("BAD %s, %s: B0 %08lX B1 %08lX gives %08lX%s, not %08lX%s\n", when, s->name, (unsigned long)b0,
		    (unsigned long)b1, (unsigned long)got, ran ? "" : " and a stop", (unsigned long)want,
		    fits ? "" : " and a stop for the timings");
	}
}

/* The two calls of the device's: false when an assert failed. */
static bool
started(void)
{
	said = NULL;

	const bool set = _reads_set();

	return set && (said == NULL);
}

static bool
flushed(void)
{
	said = NULL;
	_reads_check();

	return said == NULL;
}

int
main(void)
{
	uint32_t placed = 0;
	uint32_t refused = 0;
	uint32_t moved = 0;
	uint32_t late = 0;

	for (uint32_t i = 0; i < STATES; i++) {
		const state_t * const s = &states[i];

		for (uint32_t n0 = 0; n0 < B0_CASES; n0++) {
			uint32_t b0 = 0;
			uint32_t cpu = 0;

			for (uint32_t t = 0, n = n0; t < TIMINGS; t++, n /= B0_KINDS) {
				const uint32_t kind = n % B0_KINDS;

				b0 |= ((kind == 0) ? NONE : (kind == 1) ? NBG0_CG : CPU) << shift_of(t);
				cpu |= (kind == 2) ? (1U << t) : 0;
			}
			if (!s->cpu_takes) {
				cpu = 0;
			}
			vdp2_regs_get()->tvmd = s->tvmd;
			vdp2_regs_get()->ramctl = s->ramctl;

			uint32_t pn = 0;
			uint32_t cg = 0;

			for (uint32_t taken = 0; taken < B1_CASES; taken++) {
				uint32_t b1 = 0;

				for (uint32_t t = 0; t < TIMINGS; t++) {
					const uint32_t own = ((t & 1) == 0) ? NBG1_CG : CPU;

					b1 |= (((taken & (1U << t)) != 0) ? own : NONE) << shift_of(t);
				}

				const bool fits = wanted(~taken & ~cpu & s->timings, &pn, &cg);

				vdp2_vram_cycp_clear();
				__state_vdp2.shadow_regs.cyc[BANK_B0] = b0;
				__state_vdp2.shadow_regs.cyc[BANK_B1] = b1;
				vdp2_regs_get()->bgon = s->bgon;
				_reads_owned = false;

				const bool ran = started();

				judge("started after", s, b0, b1, ran, fits, fits ? with_reads(b1, pn, cg) : b1);
				if (fits) {
					placed++;
				} else {
					refused++;
				}
			}

			/* The flush: dbgio first, alone, and B0's pattern after it. */
			vdp2_vram_cycp_clear();
			vdp2_regs_get()->bgon = s->bgon;
			_reads_owned = false;
			if (!started()) {
				printf("BAD %s: dbgio alone doesn't start\n", s->name);
				bad++;
				continue;
			}
			(void)wanted(s->timings, &pn, &cg);

			const uint32_t alone = with_reads(NO_READS, pn, cg);
			const bool taken_now = (cpu & ((1U << pn) | (1U << cg))) != 0;
			const bool fits = !taken_now || wanted(~cpu & s->timings, &pn, &cg);

			__state_vdp2.shadow_regs.cyc[BANK_B0] = b0;

			const bool ran = flushed();

			judge("at a flush", s, b0, alone, ran, fits,
			    (taken_now && fits) ? with_reads(NO_READS, pn, cg) : alone);
			/* Closed, dbgio leaves none of its reads, wherever they were. */
			_reads_release();
			judge("closed", s, b0, alone, true, true, NO_READS);
			if (!fits) {
				late++;
			} else if (taken_now) {
				moved++;
			}
		}
	}

	printf("PLACED %lu REFUSED %lu MOVED %lu LATE %lu BAD %lu\n", (unsigned long)placed, (unsigned long)refused,
	    (unsigned long)moved, (unsigned long)late, (unsigned long)bad);

	return (bad == 0) ? 0 : 1;
}
