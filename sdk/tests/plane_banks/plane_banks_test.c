/**
 *    Name:         plane_banks_test.c
 *    Description:  The 2D layer's VDP2 banks and cycle patterns (#123) built for the PC: reads sets of
 *                  screens, one a line as sdk/tests/layer2d/plane_banks.py --list writes them, and writes each
 *                  line back with liblayer2d's answer (a plan, or the screen and what it lacks), for
 *                  plane_banks.py --check to judge by the VDP2 manual's rules. For each plan it also makes the
 *                  controls: one read moved to a timing the manual forbids, which the layer's own check must
 *                  refuse (and the script too). Exits 1 when the layer's check fails its own plan or lets a
 *                  control through, or when plane_banks_set writes other words than the plan's.
 *    Version:      0.1.0
 *    Created:      23-11-2026
 *    Modified:     23-11-2026
 *    Author:       Sebastian Toyos
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "plane_banks.h"

// A line's fields (plane_banks.py's FIELDS): the mode, nine a screen, then the vertical cell scroll
// table's size and bank and the CPU banks.
#define FIELDS_SCREEN	9
#define FIELDS		(1 + (PLANE_BANKS_SCREENS * FIELDS_SCREEN) + 3)
#define LINE_MAX	1024

// Table 3.5 (p. 40): the access commands the controls move.
#define CMD_CG		0x4
#define CMD_VCS		0xC
#define CMD_NA		0xF
#define TIMINGS_NORMAL	8
#define TIMINGS_HIRES	4

// Table 3.4 (p. 34), one bit a timing (bit k = Tk): where a character read may be, by the timing of the
// screen's pattern name read. Written here apart from plane_banks.c, as the controls' own reference.
static const uint8_t _cg_range_normal[TIMINGS_NORMAL] = { 0xF7, 0xEF, 0xCF, 0x8F, 0x0F, 0x0E, 0x0C, 0x08 };
static const uint8_t _cg_range_hires[TIMINGS_HIRES] = { 0x07, 0x0E, 0x0D, 0x0B };
// Table 3.3 (p. 34): character reads at x1 by colours; Table 3.4 binds from two, or when reduced.
static const uint8_t _cg_x1[PLANE_BANKS_COLOURS_COUNT] = { 1, 2, 4, 4, 8 };

static const char * const _lack_name[] = { "fed", "setting", "display", "space", "reads", "cpu" };

static vdp2_vram_cycp_t _written;
static int _writes;

// Stands in for Janus's: plane_banks_set's one write, kept for the test to compare with the plan.
void
vdp2_vram_cycp_set(const vdp2_vram_cycp_t *vram_cycp)
{
	_written = *vram_cycp;
	_writes++;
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
	}
	screens->vcs_size = (uint32_t)strtoul(field[FIELDS - 3], NULL, 16);
	screens->vcs_bank = _bank_field(field[FIELDS - 2]);
	screens->cpu_banks = (uint8_t)strtoul(field[FIELDS - 1], NULL, 16);
	return 0;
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

int
main(void)
{
	char line[LINE_MAX];
	char echo[LINE_MAX];
	int faults = 0;
	int plans = 0;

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
			return 2;
		}
		plane_banks_fail_t fail = plane_banks_work_out(&screens, &plan);
		if (fail.lack != PLANE_BANKS_FED) {
			printf("%s refused %u %s\n", echo, (unsigned)fail.which, _lack_name[fail.lack]);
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
	}
	fprintf(stderr, "plane_banks_test: %d plans, %d faults\n", plans, faults);
	return ((faults != 0) || (plans == 0)) ? 1 : 0;
}
