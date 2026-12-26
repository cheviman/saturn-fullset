/**
 *    Name:         plane_banks_test.c
 *    Description:  The 2D layer's VDP2 banks and cycle patterns (#123) built for the PC: reads sets of
 *                  screens, one a line as sdk/tests/layer2d/plane_banks.py --list writes them, and writes each
 *                  line back with liblayer2d's answer (a plan, or the screen and what it lacks), for
 *                  plane_banks.py --check to judge by the VDP2 manual's rules. For each plan it also makes the
 *                  controls: one read moved to a timing the manual forbids, which the layer's own check must
 *                  refuse (and the script too), two bit maps moved into one bank (Table 4.11, #214), one
 *                  screen's pattern names moved beside another's as Figure 3.3 forbids (#341), a timing more for
 *                  the CPU at a read of the other half of its VRAM (#1038), a screen that shares characters read
 *                  from another bank than they are in, or short of one of their banks (#1057), and the bytes a
 *                  program keeps at a bank's end (#179) set right up to the plan's data, which it must pass,
 *                  and one byte into it, which it must refuse. Exits 1 when the layer's check fails its own plan or lets a
 *                  control through, or when plane_banks_set writes other words than the plan's or takes a
 *                  refused set without the assert that names it. An assert of the layer the test doesn't
 *                  expect ends it with EXIT_ASSERT (#190); "plane_banks_test --assert-control" makes one
 *                  fire, for plane_banks.py --run to see the test fail by it.
 *    Version:      0.8.0
 *    Created:      23-11-2026
 *    Modified:     26-12-2026 (0.8.0: screens that read the same characters, #1057); 25-12-2026 (0.7.0: the CPU's timing at a read of the other half, #1038); 30-11-2026
 *    Author:       Sebastian Toyos
 */

#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "plane_banks.h"

// A line's fields (plane_banks.py's FIELDS): the mode, ten a screen, then the vertical cell scroll
// table's size and bank, the CPU banks, whether dbgio is started (#345) and the bytes kept at each bank's end
// (#179).
#define FIELDS_SCREEN	10
#define FIELDS_TAIL	4
#define FIELDS		(1 + (PLANE_BANKS_SCREENS * FIELDS_SCREEN) + FIELDS_TAIL + PLANE_BANKS_BANKS)
#define LINE_MAX	1024

// Table 3.5 (p. 40): the access commands the controls move.
#define CMD_CG		0x4
#define CMD_VCS		0xC
#define CMD_CPU		0xE
#define CMD_NA		0xF
#define TIMINGS_NORMAL	8
#define TIMINGS_HIRES	4

// Table 3.4 (p. 34), one bit a timing (bit k = Tk): where a character read may be, by the timing of the
// screen's pattern name read. Written here apart from plane_banks.c, as the controls' own reference.
static const uint8_t _cg_range_normal[TIMINGS_NORMAL] = { 0xF7, 0xEF, 0xCF, 0x8F, 0x0F, 0x0E, 0x0C, 0x08 };
static const uint8_t _cg_range_hires[TIMINGS_HIRES] = { 0x07, 0x0E, 0x0D, 0x0B };
// Table 3.3 (p. 34): character reads at x1 by colours; Table 3.4 binds from two, or when reduced.
static const uint8_t _cg_x1[PLANE_BANKS_COLOURS_COUNT] = { 1, 2, 4, 4, 8 };

// Figure 3.3 (p. 33): of A0 and B0, and of A1 and B1, only one can be selected for pattern name reads. The
// other bank of each bank's list, written here apart from plane_banks.c.
static const uint8_t _pn_other[PLANE_BANKS_BANKS] = { 2, 3, 0, 1 };
// The other half of each bank's VRAM (Figure 3.1, p. 27), where a timing of the CPU's takes the read (#1038).
static const uint8_t _other_half[PLANE_BANKS_BANKS] = { 1, 0, 3, 2 };

static const char * const _lack_name[] = { "fed", "setting", "display", "space", "reads", "cpu", "dbgio" };

// What plane_banks_set's assert must say of a refused set (plane_banks.h: "an assert naming the screen, or
// the CPU bank, and what it lacks"): the screen's or the bank's name, and a word for the lack.
static const char * const _screen_name[PLANE_BANKS_SCREENS] = { "NBG0", "NBG1", "NBG2", "NBG3" };
static const char * const _bank_name[PLANE_BANKS_BANKS] = { "VRAM-A0", "VRAM-A1", "VRAM-B0", "VRAM-B1" };
static const char * const _lack_word[] = { NULL, "setting", "display", "bank", "reads", "CPU", "dbgio" };

// The exit codes: a fault in the answers, a line that is not a set of screens, an assert the test doesn't
// expect (plane_banks.py's EXIT_ASSERT).
#define EXIT_FAULTS	1
#define EXIT_LINE	2
#define EXIT_ASSERT	3
// The argument that makes an assert the test doesn't expect fire: the control of what one does (#190).
#define ASSERT_CONTROL	"--assert-control"

static vdp2_vram_cycp_t _written;
static int _writes;

// Stands in for Janus's dbgio (#345): whether it is started, as each set of the input says.
static bool _dbgio_started;

bool
dbgio_vdp2_default_started(void)
{
	return _dbgio_started;
}

// Stands in for Janus's (#444): the test's sets are of the narrow modes' bytes, DBGIO_BYTES.
uint32_t
dbgio_vdp2_default_size(void)
{
	return 0x4000UL;
}

// dbgio's screen, its bank and its bytes there (dbgio/dbgio.h), written here apart from plane_banks.c.
#define DBGIO_SCREEN	3
#define DBGIO_BANK	3
#define DBGIO_BYTES	0x4000UL

// Stands in for Janus's: plane_banks_set's one write, kept for the test to compare with the plan.
void
vdp2_vram_cycp_set(const vdp2_vram_cycp_t *vram_cycp)
{
	_written = *vram_cycp;
	_writes++;
}

// What a failed assert of the layer does here (#190): ../vdp2/host/assert.h sends it to
// vdp2_test_assert_failed, as in vdp2_test. While plane_banks_set is given a set the plan refuses, the assert
// is the answer plane_banks.h promises and the test jumps back with its text; any other is a fault of the
// layer or of the test, so it is printed and ends the test with a code of its own.
static jmp_buf _assert_jump;
static volatile bool _assert_armed = false;
static const char *volatile _assert_text = NULL;

void
vdp2_test_assert_failed(const char *file, int line, const char *expression)
{
	if (_assert_armed) {
		_assert_text = expression;
		longjmp(_assert_jump, 1);
	}
	fflush(stdout);
	fprintf(stderr, "plane_banks_test: %s:%d: an assert the test doesn't expect: %s\n", file, line, expression);
	exit(EXIT_ASSERT);
}

// plane_banks_set on a set the plan refuses: the text of the assert it stops with, NULL when it returns.
static const char *
_set_assert(const plane_banks_screens_t *screens)
{
	plane_banks_plan_t plan;

	_assert_text = NULL;
	_assert_armed = true;
	if (setjmp(_assert_jump) == 0) {
		(void)plane_banks_set(screens, &plan);
		_assert_armed = false;
		return NULL;
	}
	_assert_armed = false;
	return _assert_text;
}

static uint8_t
_bank_field(const char *field)
{
	return (strcmp(field, "-") == 0) ? PLANE_BANKS_ANY : (uint8_t)strtoul(field, NULL, 10);
}

static int
_colours(unsigned long count)
{
	static const unsigned long counts[PLANE_BANKS_COLOURS_COUNT] = { 16, 256, 2048, 32768, 16770000 };

	for (int i = 0; i < PLANE_BANKS_COLOURS_COUNT; i++) {
		if (counts[i] == count) {
			return i;
		}
	}
	return -1;
}

// Parses a line into screens; 0, or -1 for a line that is not one.
static int
_parse(char *line, plane_banks_screens_t *screens)
{
	char *field[FIELDS];
	int count = 0;

	for (char *token = strtok(line, " \t\r\n"); (token != NULL) && (count < FIELDS);
	    token = strtok(NULL, " \t\r\n")) {
		field[count++] = token;
	}
	if (count != FIELDS) {
		return -1;
	}
	memset(screens, 0, sizeof(*screens));
	screens->hires = (strcmp(field[0], "1") == 0);
	for (int n = 0; n < PLANE_BANKS_SCREENS; n++) {
		char **f = &field[1 + (n * FIELDS_SCREEN)];
		plane_banks_screen_t *s = &screens->nbg[n];
		int colours = _colours(strtoul(f[2], NULL, 10));

		if (colours < 0) {
			return -1;
		}
		s->on = (strcmp(f[0], "1") == 0);
		s->bitmap = (strcmp(f[1], "1") == 0);
		s->colours = (plane_banks_colours_t)colours;
		s->reduction = (uint8_t)strtoul(f[3], NULL, 10);
		s->vcs = (strcmp(f[4], "1") == 0);
		s->pn_size = (uint32_t)strtoul(f[5], NULL, 16);
		s->cg_size = (uint32_t)strtoul(f[6], NULL, 16);
		s->pn_bank = _bank_field(f[7]);
		s->cg_bank = _bank_field(f[8]);
		s->cg_shared = (strcmp(f[9], "-") == 0) ? 0 : PLANE_BANKS_CG_SHARED(strtoul(f[9], NULL, 10));
	}
	char **tail = &field[FIELDS - PLANE_BANKS_BANKS - FIELDS_TAIL];

	screens->vcs_size = (uint32_t)strtoul(tail[0], NULL, 16);
	screens->vcs_bank = _bank_field(tail[1]);
	screens->cpu_banks = (uint8_t)strtoul(tail[2], NULL, 16);
	screens->dbgio = (strcmp(tail[3], "1") == 0);
	for (int b = 0; b < PLANE_BANKS_BANKS; b++) {
		screens->reserved[b] = (uint32_t)strtoul(tail[FIELDS_TAIL + b], NULL, 16);
	}
	return 0;
}

// The set's line with other bytes kept: the line's last fields are the bytes kept, so they are cut and
// written again.
static void
_line_kept(char *out, const char *echo, const uint32_t reserved[PLANE_BANKS_BANKS])
{
	size_t cut = strlen(echo);

	for (int b = 0; b < PLANE_BANKS_BANKS; b++) {
		while ((cut > 0) && (echo[cut - 1] != ' ')) {
			cut--;
		}
		cut -= (cut > 0) ? 1 : 0;
	}
	int length = sprintf(out, "%.*s", (int)cut, echo);
	for (int b = 0; b < PLANE_BANKS_BANKS; b++) {
		length += sprintf(&out[length], " %lX", (unsigned long)reserved[b]);
	}
}

static void
_bank_print(uint8_t bank)
{
	if (bank == PLANE_BANKS_NONE) {
		printf(" -");
	} else {
		printf(" %u", (unsigned)bank);
	}
}

static void
_plan_print(const char *echo, const char *kind, const plane_banks_plan_t *plan)
{
	printf("%s %s", echo, kind);
	for (int n = 0; n < PLANE_BANKS_SCREENS; n++) {
		_bank_print(plan->pn_bank[n]);
		_bank_print(plan->cg_bank[n]);
	}
	_bank_print(plan->vcs_bank);
	for (int b = 0; b < PLANE_BANKS_BANKS; b++) {
		printf(" %08lX", (unsigned long)plan->cycp.pt[b].raw);
	}
	printf("\n");
}

// The command at timing t of bank b: T0 in bits 31-28 of the bank's word, as the registers hold it (p. 38).
static uint8_t
_slot(const plane_banks_plan_t *plan, int b, int t)
{
	return (uint8_t)((plan->cycp.pt[b].raw >> (28 - (4 * t))) & 0xF);
}

static void
_slot_set(plane_banks_plan_t *plan, int b, int t, uint8_t cmd)
{
	uint32_t shift = (uint32_t)(28 - (4 * t));

	plan->cycp.pt[b].raw = (plan->cycp.pt[b].raw & ~(0xFUL << shift)) | ((uint32_t)cmd << shift);
}

// A control the layer must refuse: prints it, or reports the layer letting it through. Returns the faults.
static int
_control(const char *echo, const plane_banks_screens_t *screens, const plane_banks_plan_t *control,
    const char *what)
{
	if (plane_banks_check(screens, control)) {
		printf("FAIL %s: the layer's check lets through %s\n", echo, what);
		return 1;
	}
	_plan_print(echo, "control", control);
	return 0;
}

// Table 3.4's control: the first character read of a limited screen that, moved to a free timing of its
// bank outside its pattern name read's range, leaves that range short.
static int
_control_table_3_4(const char *echo, const plane_banks_screens_t *screens, const plane_banks_plan_t *plan)
{
	const int timings = screens->hires ? TIMINGS_HIRES : TIMINGS_NORMAL;
	const uint8_t *range = screens->hires ? _cg_range_hires : _cg_range_normal;

	for (int n = 0; n < PLANE_BANKS_SCREENS; n++) {
		const plane_banks_screen_t *s = &screens->nbg[n];
		uint8_t cg1 = _cg_x1[s->colours];

		if (!s->on || s->bitmap || ((s->reduction == 1) && (cg1 < 2))) {
			continue;
		}
		int pb = plan->pn_bank[n];
		for (int pt = 0; pt < timings; pt++) {
			if (_slot(plan, pb, pt) != n) {
				continue;
			}
			for (int b = 0; b < PLANE_BANKS_BANKS; b++) {
				for (int from = 0; from < timings; from++) {
					if (((range[pt] >> from) & 1) == 0 || (_slot(plan, b, from) != (CMD_CG + n))) {
						continue;
					}
					for (int to = 0; to < timings; to++) {
						if (((range[pt] >> to) & 1) != 0 || (_slot(plan, b, to) != CMD_NA)) {
							continue;
						}
						plane_banks_plan_t control = *plan;
						int inside = 0;

						_slot_set(&control, b, from, CMD_NA);
						_slot_set(&control, b, to, (uint8_t)(CMD_CG + n));
						for (int t = 0; t < timings; t++) {
							inside += ((range[pt] >> t) & 1) && (_slot(&control, b, t) == (CMD_CG + n));
						}
						if (inside < cg1) {
							return _control(echo, screens, &control, "a character read outside Table 3.4's range");
						}
					}
				}
			}
		}
	}
	return 0;
}

// Figure 3.5's control: NBG0's vertical cell scroll read moved to T2, or NBG1's to T3, when that timing is free.
static int
_control_figure_3_5(const char *echo, const plane_banks_screens_t *screens, const plane_banks_plan_t *plan)
{
	for (int n = 0; n < 2; n++) {
		int b = plan->vcs_bank;
		int to = 2 + n;

		if (!screens->nbg[n].on || !screens->nbg[n].vcs || (_slot(plan, b, to) != CMD_NA)) {
			continue;
		}
		for (int t = 0; t < to; t++) {
			if (_slot(plan, b, t) == (CMD_VCS + n)) {
				plane_banks_plan_t control = *plan;

				_slot_set(&control, b, t, CMD_NA);
				_slot_set(&control, b, to, (uint8_t)(CMD_VCS + n));
				return _control(echo, screens, &control,
				    "a vertical cell scroll read outside Figure 3.5's timings");
			}
		}
	}
	return 0;
}

// Whether another screen says it reads screen n's characters (#1057).
static bool
_cg_read_by_others(const plane_banks_screens_t *screens, int n)
{
	for (int m = 0; m < PLANE_BANKS_SCREENS; m++) {
		if (screens->nbg[m].on && (screens->nbg[m].cg_shared == PLANE_BANKS_CG_SHARED(n))) {
			return true;
		}
	}
	return false;
}

// Table 4.11's control (p. 97; #214): two bit maps of one bank each, in two banks, whose bytes would fit in the
// first one's bank. The second is moved there, its character reads to free timings of that bank, so the plan
// breaks the rule that a bit map starts at its bank's start, and both checks must
// refuse it.
static int
_control_table_4_11(const char *echo, const plane_banks_screens_t *screens, const plane_banks_plan_t *plan)
{
	for (int n = 0; n < PLANE_BANKS_SCREENS; n++) {
		for (int m = n + 1; m < PLANE_BANKS_SCREENS; m++) {
			const plane_banks_screen_t * const a = &screens->nbg[n];
			const plane_banks_screen_t * const c = &screens->nbg[m];
			const uint8_t to = plan->cg_bank[n];
			const uint8_t from = plan->cg_bank[m];

			// Bit maps that others read stay where those reads are (#1057).
			if ((a->cg_shared != 0) || (c->cg_shared != 0) || _cg_read_by_others(screens, m)) {
				continue;
			}
			if (!a->on || !a->bitmap || !c->on || !c->bitmap || (c->cg_bank != PLANE_BANKS_ANY) ||
			    (to == from) || (a->cg_size > PLANE_BANKS_BANK_SIZE) || (c->cg_size > PLANE_BANKS_BANK_SIZE) ||
			    ((a->cg_size + c->cg_size) > (PLANE_BANKS_BANK_SIZE - screens->reserved[to]))) {
				continue;
			}
			plane_banks_plan_t control = *plan;
			bool moved = true;

			const int timings = screens->hires ? TIMINGS_HIRES : TIMINGS_NORMAL;

			control.cg_bank[m] = to;
			for (int t = 0; moved && (t < timings); t++) {
				if (_slot(plan, from, t) != (CMD_CG + m)) {
					continue;
				}
				int free = -1;

				for (int u = 0; (u < timings) && (free < 0); u++) {
					if (_slot(&control, to, u) == CMD_NA) {
						free = u;
					}
				}
				if (free < 0) {
					moved = false;
					break;
				}
				_slot_set(&control, from, t, CMD_NA);
				_slot_set(&control, to, free, (uint8_t)(CMD_CG + m));
			}
			if (moved) {
				return _control(echo, screens, &control, "two bit maps in one bank (Table 4.11)");
			}
		}
	}
	return 0;
}

// The bytes kept at a bank's end: dbgio's at least in its bank, when it is started (#345).
static uint32_t
_kept(const plane_banks_screens_t *screens, int b)
{
	const uint32_t reserved = screens->reserved[b];

	return (screens->dbgio && (b == DBGIO_BANK) && (reserved < DBGIO_BYTES)) ? DBGIO_BYTES : reserved;
}

// The bytes of each bank the plan's data takes, counted here apart from plane_banks.c: each piece from the
// start of its first bank, 20000H a bank it goes through and the rest in its last (plane_banks.h).
static void
_piece(uint32_t used[PLANE_BANKS_BANKS], uint32_t size, uint8_t first)
{
	for (int b = first; (size > 0) && (b < PLANE_BANKS_BANKS); b++) {
		const uint32_t part = (size < PLANE_BANKS_BANK_SIZE) ? size : PLANE_BANKS_BANK_SIZE;

		used[b] += part;
		size -= part;
	}
}

// Every piece of the plan's data, by _piece.
static void
_plan_used(const plane_banks_screens_t *screens, const plane_banks_plan_t *plan,
    uint32_t used[PLANE_BANKS_BANKS])
{
	bool vcs = false;

	memset(used, 0, sizeof(uint32_t) * PLANE_BANKS_BANKS);
	for (int n = 0; n < PLANE_BANKS_SCREENS; n++) {
		const plane_banks_screen_t *s = &screens->nbg[n];

		if (!s->on) {
			continue;
		}
		if (!s->bitmap) {
			_piece(used, s->pn_size, plan->pn_bank[n]);
		}
		// Bytes several screens read are there once, the most any of them reads (#1057).
		if (s->cg_shared == 0) {
			uint32_t size = s->cg_size;

			for (int m = 0; m < PLANE_BANKS_SCREENS; m++) {
				const plane_banks_screen_t * const reader = &screens->nbg[m];

				if (reader->on && (reader->cg_shared == PLANE_BANKS_CG_SHARED(n)) && (reader->cg_size > size)) {
					size = reader->cg_size;
				}
			}
			_piece(used, size, plan->cg_bank[n]);
		}
		vcs = vcs || s->vcs;
	}
	if (vcs) {
		_piece(used, screens->vcs_size, plan->vcs_bank);
	}
}

// Figure 3.3's control (p. 33, #341): one screen's pattern names, with their reads at the same timings, moved
// to the bank that can't be selected beside another screen's. That bank has the room and those timings free, and
// the other half of its VRAM doesn't give them to the CPU,
// so every other rule still passes, which plane_banks.py checks ("names"), and the layer's check must refuse
// the plan for this rule alone.
static int
_control_figure_3_3(const char *echo, const plane_banks_screens_t *screens, const plane_banks_plan_t *plan)
{
	uint32_t used[PLANE_BANKS_BANKS];

	_plan_used(screens, plan, used);
	for (int n = 0; n < PLANE_BANKS_SCREENS; n++) {
		for (int m = 0; m < PLANE_BANKS_SCREENS; m++) {
			const plane_banks_screen_t * const stays = &screens->nbg[n];
			const plane_banks_screen_t * const moves = &screens->nbg[m];

			if ((n == m) || !stays->on || stays->bitmap || !moves->on || moves->bitmap ||
			    (moves->pn_bank != PLANE_BANKS_ANY) || (moves->pn_size > PLANE_BANKS_BANK_SIZE)) {
				continue;
			}
			const uint8_t from = plan->pn_bank[m];
			const uint8_t to = _pn_other[plan->pn_bank[n]];

			if ((used[to] + moves->pn_size + _kept(screens, to)) > PLANE_BANKS_BANK_SIZE) {
				continue;
			}
			plane_banks_plan_t control = *plan;
			bool moved = true;

			control.pn_bank[m] = to;
			for (int t = 0; t < TIMINGS_NORMAL; t++) {
				if (_slot(plan, from, t) != m) {
					continue;
				}
				moved = moved && (_slot(plan, to, t) == CMD_NA) && (_slot(plan, _other_half[to], t) != CMD_CPU);
				_slot_set(&control, from, t, CMD_NA);
				_slot_set(&control, to, t, (uint8_t)m);
			}
			if (!moved) {
				continue;
			}
			if (plane_banks_check(screens, &control)) {
				printf("FAIL %s: the layer's check lets through pattern names in both banks of one of Figure "
				    "3.3's lists\n", echo);
				return 1;
			}
			_plan_print(echo, "names", &control);
			return 0;
		}
	}
	return 0;
}

// The control of the CPU's timings (#1038): one more in a CPU bank, at a timing the plan leaves with no access there
// because the other half of the VRAM has a read at it. Every other rule still passes, which plane_banks.py checks
// ("taken"), and the layer's check must refuse the plan for this rule alone.
static int
_control_cpu_timing(const char *echo, const plane_banks_screens_t *screens, const plane_banks_plan_t *plan)
{
	const int timings = screens->hires ? TIMINGS_HIRES : TIMINGS_NORMAL;

	for (int b = 0; b < PLANE_BANKS_BANKS; b++) {
		for (int t = 0; ((screens->cpu_banks >> b) & 1) && (t < timings); t++) {
			const uint8_t other = _slot(plan, _other_half[b], t);

			if ((_slot(plan, b, t) != CMD_NA) || (other == CMD_NA) || (other == CMD_CPU)) {
				continue;
			}
			plane_banks_plan_t control = *plan;

			_slot_set(&control, b, t, CMD_CPU);
			if (plane_banks_check(screens, &control)) {
				printf("FAIL %s: the layer's check lets through a timing of the CPU's at a read of the other half\n",
				    echo);
				return 1;
			}
			_plan_print(echo, "taken", &control);
			return 0;
		}
	}
	return 0;
}

// #1057's controls, for the first screen that shares characters. Its reads and its bank moved to one that has those
// timings free, where the characters aren't: every other rule passes when the bank also has the room. And its reads
// in the characters' last bank removed, as if the shared bytes were read once. The layer's check must refuse both,
// and so must the script's. Returns the faults.
static int
_control_shared(const char *echo, const plane_banks_screens_t *screens, const plane_banks_plan_t *plan)
{
	int faults = 0;

	for (int n = 0; n < PLANE_BANKS_SCREENS; n++) {
		const plane_banks_screen_t * const s = &screens->nbg[n];
		const uint8_t cmd = (uint8_t)(CMD_CG + n);
		const uint8_t from = plan->cg_bank[n];

		if (!s->on || (s->cg_shared == 0)) {
			continue;
		}
		if (plan->cg_bank[s->cg_shared - 1] != from) {
			printf("FAIL %s: NBG%d's characters aren't in the bank of the ones it shares\n", echo, n);
			faults++;
		}
		int last = from;

		for (int b = from; b < PLANE_BANKS_BANKS; b++) {
			for (int t = 0; t < TIMINGS_NORMAL; t++) {
				last = (_slot(plan, b, t) == cmd) ? b : last;
			}
		}
		plane_banks_plan_t control = *plan;

		for (int t = 0; t < TIMINGS_NORMAL; t++) {
			if (_slot(plan, last, t) == cmd) {
				_slot_set(&control, last, t, CMD_NA);
			}
		}
		faults += _control(echo, screens, &control, "shared characters a screen doesn't read in each bank");
		for (int to = 0; (last == from) && (to < PLANE_BANKS_BANKS); to++) {
			bool moved = (to != from);

			control = *plan;
			control.cg_bank[n] = (uint8_t)to;
			for (int t = 0; moved && (t < TIMINGS_NORMAL); t++) {
				if (_slot(plan, from, t) == cmd) {
					moved = (_slot(plan, to, t) == CMD_NA) && (_slot(plan, _other_half[to], t) != CMD_CPU);
					_slot_set(&control, from, t, CMD_NA);
					_slot_set(&control, to, t, cmd);
				}
			}
			if (moved) {
				faults += _control(echo, screens, &control, "shared characters read from another bank");
				break;
			}
		}
		break;
	}
	return faults;
}

// #179's controls, on the bank that holds the most: the plan with every byte past that bank's data kept,
// which the layer's check must pass ("full"), and with one byte more kept, the data's last, which it must
// refuse ("kept"). The other banks keep what the set gave them. Returns the faults.
static int
_control_kept(const char *echo, const plane_banks_screens_t *screens, const plane_banks_plan_t *plan)
{
	uint32_t used[PLANE_BANKS_BANKS];
	char line[LINE_MAX];
	int most = 0;
	int faults = 0;

	_plan_used(screens, plan, used);
	for (int b = 1; b < PLANE_BANKS_BANKS; b++) {
		most = (used[b] > used[most]) ? b : most;
	}
	if ((used[most] == 0) || (used[most] > PLANE_BANKS_BANK_SIZE)) {
		return 0;
	}
	// The script checks that the set passes with nothing kept. In dbgio's bank its bytes would stay kept, so
	// the bytes past them are dbgio_cases's (#345).
	if (screens->dbgio && (most == DBGIO_BANK)) {
		return 0;
	}
	plane_banks_screens_t full = *screens;

	full.reserved[most] = PLANE_BANKS_BANK_SIZE - used[most];
	_line_kept(line, echo, full.reserved);
	if (!plane_banks_check(&full, plan)) {
		printf("FAIL %s: the layer's check refuses its plan with the bytes past the data kept\n", line);
		faults++;
	}
	_plan_print(line, "full", plan);

	plane_banks_screens_t kept = full;

	kept.reserved[most]++;
	_line_kept(line, echo, kept.reserved);
	if (plane_banks_check(&kept, plan)) {
		printf("FAIL %s: the layer's check lets through data in the bytes kept\n", line);
		return faults + 1;
	}
	_plan_print(line, "kept", plan);
	return faults;
}

// dbgio's controls (#345). plane_banks_check must refuse the plan without dbgio's two reads, and with its
// pattern names read from another bank. plane_banks_set must stop on an assert, and write nothing, when the set
// says dbgio is started and it isn't, or the other way round. Returns the faults.
static int
_control_dbgio(const char *echo, const plane_banks_screens_t *screens, const plane_banks_plan_t *plan)
{
	int faults = 0;

	if (screens->dbgio) {
		plane_banks_plan_t removed = *plan;

		for (int t = 0; t < TIMINGS_NORMAL; t++) {
			const uint8_t cmd = _slot(plan, DBGIO_BANK, t);

			if ((cmd == DBGIO_SCREEN) || (cmd == (CMD_CG + DBGIO_SCREEN))) {
				_slot_set(&removed, DBGIO_BANK, t, CMD_NA);
			}
		}
		if (plan->pn_bank[DBGIO_SCREEN] != DBGIO_BANK || plan->cg_bank[DBGIO_SCREEN] != DBGIO_BANK) {
			printf("FAIL %s: the plan's NBG3 is not in dbgio's bank\n", echo);
			faults++;
		}
		faults += _control(echo, screens, &removed, "a plan without dbgio's reads");
	}

	const int writes = _writes;

	_dbgio_started = !screens->dbgio;
	const char *text = _set_assert(screens);

	_dbgio_started = screens->dbgio;
	if ((text == NULL) || (strstr(text, "dbgio is started") == NULL)) {
		printf("FAIL %s: plane_banks_set takes a set that doesn't say whether dbgio is started: %s\n", echo,
		    (text == NULL) ? "no assert" : text);
		faults++;
	}
	if (_writes != writes) {
		printf("FAIL %s: plane_banks_set wrote the cycle patterns of a set that doesn't say whether dbgio is "
		    "started\n", echo);
		faults++;
	}
	return faults;
}

int
main(int argc, char **argv)
{
	char line[LINE_MAX];
	char echo[LINE_MAX];
	int faults = 0;
	int plans = 0;

	if ((argc > 1) && (strcmp(argv[1], ASSERT_CONTROL) == 0)) {
		plane_banks_plan_t plan;

		// No set of screens: plane_banks_work_out's own assert, which no line of the input reaches.
		(void)plane_banks_work_out(NULL, &plan);
		fprintf(stderr, "plane_banks_test: the control's assert did not fire\n");
		return 0;
	}

	while (fgets(line, sizeof(line), stdin) != NULL) {
		plane_banks_screens_t screens;
		plane_banks_plan_t plan;

		line[strcspn(line, "\r\n")] = '\0';
		if (line[0] == '\0') {
			continue;
		}
		strcpy(echo, line);
		if (_parse(line, &screens) != 0) {
			fprintf(stderr, "plane_banks_test: not a set of screens: %s\n", echo);
			return EXIT_LINE;
		}
		_dbgio_started = screens.dbgio;
		plane_banks_fail_t fail = plane_banks_work_out(&screens, &plan);
		if (fail.lack != PLANE_BANKS_FED) {
			const char *name = (fail.lack == PLANE_BANKS_LACK_CPU) ? _bank_name[fail.which] :
			    _screen_name[fail.which];
			int writes = _writes;
			const char *text = _set_assert(&screens);

			printf("%s refused %u %s\n", echo, (unsigned)fail.which, _lack_name[fail.lack]);
			if ((text == NULL) || (strstr(text, name) == NULL) || (strstr(text, _lack_word[fail.lack]) == NULL)) {
				printf("FAIL %s: plane_banks_set's assert does not name %s and what it lacks: %s\n", echo, name,
				    (text == NULL) ? "no assert" : text);
				faults++;
			}
			if (_writes != writes) {
				printf("FAIL %s: plane_banks_set wrote the cycle patterns of a refused set\n", echo);
				faults++;
			}
			// A refused screen that is dbgio's is named as dbgio's, not as the program's (#345).
			if (screens.dbgio && (fail.lack != PLANE_BANKS_LACK_CPU) && (fail.which == DBGIO_SCREEN) &&
			    ((text == NULL) || (strstr(text, "dbgio's") == NULL))) {
				printf("FAIL %s: plane_banks_set's assert does not say NBG3 is dbgio's\n", echo);
				faults++;
			}
			continue;
		}
		plans++;
		_plan_print(echo, "plan", &plan);
		if (!plane_banks_check(&screens, &plan)) {
			printf("FAIL %s: the layer's check refuses the layer's plan\n", echo);
			faults++;
		}
		plane_banks_plan_t set;
		int writes = _writes;
		plane_banks_fail_t set_fail = plane_banks_set(&screens, &set);
		if ((set_fail.lack != PLANE_BANKS_FED) || (_writes != writes + 1) ||
		    (memcmp(&_written, &plan.cycp, sizeof(_written)) != 0)) {
			printf("FAIL %s: plane_banks_set wrote other words than the plan's\n", echo);
			faults++;
		}
		faults += _control_table_3_4(echo, &screens, &plan);
		faults += _control_figure_3_5(echo, &screens, &plan);
		faults += _control_table_4_11(echo, &screens, &plan);
		faults += _control_figure_3_3(echo, &screens, &plan);
		faults += _control_cpu_timing(echo, &screens, &plan);
		faults += _control_shared(echo, &screens, &plan);
		faults += _control_kept(echo, &screens, &plan);
		faults += _control_dbgio(echo, &screens, &plan);
	}
	fprintf(stderr, "plane_banks_test: %d plans, %d faults\n", plans, faults);
	return ((faults != 0) || (plans == 0)) ? EXIT_FAULTS : 0;
}
