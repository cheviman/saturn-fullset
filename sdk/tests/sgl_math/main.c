/**
 *    Name:         main.c
 *    Description:  libsgl's math module against spec/sgl/math.md (#18) and spec/sgl/records/ (#1254): each case makes
 *                  the calls of one of
 *                  math.md's records, from the state a program starts in, and prints what the record shows (the
 *                  matrix read back, the values returned, what was written through a pointer) over the master's
 *                  SCI; sgl_math.py reads them from --sci-out and compares them with the records.
 *    Version:      0.2.0
 *    Created:      28-11-2026
 *    Modified:     31-12-2026 (0.2.0: every record of slInversMatrix, slLookAt and slScrMatConv, from records.h, and
 *                  their cycles, #1254)
 *                  15-12-2026 (0.1.3: libsgl's DEGtoANG, interface.json's since #546, in place of the local copy)
 *                  08-12-2026 (0.1.2: the cost of slRotY, slTranslate and slCalcPoint, #569)
 *    Author:       Sebastian Toyos
 *
 *    The cases run after slInitSystem and 8 frames, as the records' probe program does (spec/README.md, "The
 *    behavior is measured"). It is also what lets them print: libsgl's start touches no chip, as SGL's doesn't, and
 *    the SCI stdout goes out through is set up in slInitSystem (__cpu_init, by __sys_init_kept, #269).
 *
 *    A line is "<case> <hex>": the matrix as its 12 FIXED in row order, or what was written through the
 *    pointer, eight hex digits a value, as math.md writes its records; or "<case> ret <v> <v>..." for values
 *    returned. The cases whose arguments math.md doesn't give (slMultiMatrix's probe_mat, slCalcVector's
 *    src1..src3, the first slLookAt record's cam and tgt, slConvert3Dto2DFX's pos) are not here. The #256
 *    cases of slLookAt and slInversMatrix take their inputs from math.md (the cameras and targets, the
 *    matrices' "before" words); their expected words are read from it by sgl_math.py.
 *
 *    records.h is written by sgl_math.py from spec/sgl/records/: the cases' words in and out. Each set prints
 *    "records <set> <cases> <exact>", and its first misses "recordmiss <set> <case> <word> <got> <want>".
 */

#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#include <sgl.h>

/* The kinds of record: how main.c's _records_run sets the matrix up and what it calls. */
#define TEST_RECORD_INVERSE		0
#define TEST_RECORD_LOOKAT_UNIT		1
#define TEST_RECORD_LOOKAT		2
#define TEST_RECORD_CONVERT		3
/* The most words a record takes in: a matrix, a camera, a target and an angle. */
#define TEST_RECORD_IN			19

typedef struct {
	uint32_t in[TEST_RECORD_IN];
	uint32_t out[12];
} test_record_t;

typedef struct {
	const char *name;
	uint32_t kind;
	const test_record_t *records;
	uint32_t count;
} test_record_set_t;

#include "records.h"

/* toFIXED as math.md's records use it: slCalcPoint's record gives toFIXED(-0.2) as FFFFCCCD and toFIXED(0.1)
 * as 00001999, the value times 65536 cut towards zero, which C's conversion does. */
#define TEST_FIXED(x)		((FIXED)((x) * 65536.0))

#define TEST_MATRIX_VALUES	12
#define TEST_POINT_VALUES	3
#define TEST_NAME_LENGTH	24

/* The start of the records' probe program: slInitSystem's arguments are system.md's m224 run's (TV_320x224, which
 * interface.json doesn't name, no textures, a frame count of 1), and the 8 frames are spec/README.md's. */
#define TEST_TV_320X224		0x0000
#define TEST_FRAMES		1
#define TEST_WARM_UP		8

/* The cost of the transforms a model's points take (#569): passes of TEST_COST_ITERATIONS loops of slRotY,
 * slTranslate and slCalcPoint, each pass from the start state with the same arguments, and passes of the loop
 * with no call (e), the baseline. The FRT counts at phi/8 (_cost): a pass must stay under one FRC wrap's 65536
 * ticks, which sgl_math.py checks. The last pass's matrix and point are printed whole ("costsum"): a libsgl that
 * gives SGL's products bit for bit leaves them the same. The arguments are volatile, so LTO works none of it out
 * from constants. */
#define TEST_COST_ITERATIONS	256UL
#define TEST_COST_SCHEDULE	"essssse"
#define TEST_COST_PASSES	(sizeof(TEST_COST_SCHEDULE) - 1)
#define TEST_COST_CALLS		's'
/* The SH-2's interrupt mask that holds off every interrupt during a pass (SR's I3-I0 at 15). */
#define TEST_COST_MASK		15U

/* The inverse's and the look-at's passes (#1254): a call costs thousands of cycles, so fewer loops keep a pass under
 * a wrap of the FRT. Each loop loads the matrix first; the baseline (e) only loads it. */
#define TEST_HEAVY_ITERATIONS	64UL
#define TEST_HEAVY_PASSES	3
#define TEST_RECORD_MISSES_SHOWN	3

static volatile ANGLE _cost_angle_step = 0x0123;
static volatile FIXED _cost_move[TEST_POINT_VALUES] = { 0x00018000, (FIXED)0xFFFF4000, 0x00002AAA };
static volatile FIXED _cost_point[TEST_POINT_VALUES] = { 0x000A0000, (FIXED)0xFFFB8000, 0x00142000 };
static FIXED _cost_out[TEST_POINT_VALUES];
static cpu_perf_t _cost_perf[TEST_COST_PASSES];

/* The math module's state, which each case starts from as a program starts (math_internal.h): a unit matrix at
 * level 1 above a unit one. */
extern void _sgl_matrix_reset(void);

static void
_start_state(void)
{
	_sgl_matrix_reset();
}

static void
_print_values(const char *name, const FIXED *values, uint32_t count)
{
	printf("%s ", name);
	for (uint32_t i = 0; i < count; i++) {
		printf("%08lX", (unsigned long)(uint32_t)values[i]);
	}
	printf("\n");
}

static void
_print_current(const char *name)
{
	FIXED m[4][3];

	slGetMatrix(m);
	_print_values(name, &m[0][0], TEST_MATRIX_VALUES);
}

static void
_print_returns(const char *name, bool a, bool b, bool c)
{
	printf("%s ret %d %d %d\n", name, a ? 1 : 0, b ? 1 : 0, c ? 1 : 0);
}

static void
_cost_pass(uint32_t pass)
{
	const bool calls = (TEST_COST_SCHEDULE[pass] == TEST_COST_CALLS);
	const uint8_t mask = cpu_intc_mask_get();
	ANGLE angle = 0;

	_start_state();
	cpu_intc_mask_set(TEST_COST_MASK);
	cpu_perf_clear(&_cost_perf[pass]);
	cpu_perf_start(&_cost_perf[pass]);
	for (uint32_t i = 0; i < TEST_COST_ITERATIONS; i++) {
		angle += _cost_angle_step;
		if (calls) {
			slRotY(angle);
			slTranslate(_cost_move[0], _cost_move[1], _cost_move[2]);
			slCalcPoint(_cost_point[0], _cost_point[1], _cost_point[2], _cost_out);
		}
	}
	cpu_perf_stop(&_cost_perf[pass]);
	cpu_intc_mask_set(mask);
}

static void
_cost(void)
{
	FIXED m[4][3];

	/* Not libsgl's phi/128 (#1055): the finest tick. */
	cpu_frt_init(CPU_FRT_CLOCK_DIV_8);
	cpu_perf_init();
	for (uint32_t p = 0; p < TEST_COST_PASSES; p++) {
		_cost_pass(p);
		if (TEST_COST_SCHEDULE[p] == TEST_COST_CALLS) {
			slGetMatrix(m);
		}
	}

	printf("cost %lu %u", (unsigned long)TEST_COST_ITERATIONS, (unsigned int)_cost_perf[0].clock_div);
	for (uint32_t p = 0; p < TEST_COST_PASSES; p++) {
		printf(" %c%lu", TEST_COST_SCHEDULE[p], (unsigned long)cpu_perf_ticks_get(&_cost_perf[p]));
	}
	printf("\n");
	printf("costsum ");
	for (uint32_t i = 0; i < TEST_MATRIX_VALUES; i++) {
		printf("%08lX", (unsigned long)(uint32_t)(&m[0][0])[i]);
	}
	for (uint32_t i = 0; i < TEST_POINT_VALUES; i++) {
		printf("%08lX", (unsigned long)(uint32_t)_cost_out[i]);
	}
	printf("\n");
}

static void
_records_run(const test_record_set_t *set)
{
	uint32_t exact = 0;
	uint32_t shown = 0;

	for (uint32_t k = 0; k < set->count; k++) {
		const test_record_t * const record = &set->records[k];
		FIXED in[TEST_RECORD_IN];
		FIXED m[4][3];

		for (uint32_t i = 0; i < TEST_RECORD_IN; i++) {
			in[i] = (FIXED)record->in[i];
		}
		for (uint32_t i = 0; i < TEST_MATRIX_VALUES; i++) {
			(&m[0][0])[i] = in[i];
		}
		if (set->kind == TEST_RECORD_LOOKAT_UNIT) {
			slUnitMatrix(CURRENT);
			slLookAt(&in[0], &in[3], (ANGLE)in[6]);
		} else {
			slLoadMatrix(m);
			if (set->kind == TEST_RECORD_INVERSE) {
				slInversMatrix();
			} else if (set->kind == TEST_RECORD_LOOKAT) {
				slLookAt(&in[TEST_MATRIX_VALUES], &in[TEST_MATRIX_VALUES + 3],
				    (ANGLE)in[TEST_MATRIX_VALUES + 6]);
			} else {
				slScrMatConv();
			}
		}
		slGetMatrix(m);

		uint32_t misses = 0;

		for (uint32_t i = 0; i < TEST_MATRIX_VALUES; i++) {
			if ((uint32_t)(&m[0][0])[i] == record->out[i]) {
				continue;
			}
			if ((misses == 0) && (shown < TEST_RECORD_MISSES_SHOWN)) {
				printf("recordmiss %s %lu %lu %08lX %08lX\n", set->name, (unsigned long)k, (unsigned long)i,
				    (unsigned long)(uint32_t)(&m[0][0])[i], (unsigned long)record->out[i]);
				shown++;
			}
			misses++;
		}
		exact += (misses == 0) ? 1 : 0;
	}
	printf("records %s %lu %lu\n", set->name, (unsigned long)set->count, (unsigned long)exact);
}

/* The cycles of slInversMatrix (on a turned, scaled and moved matrix) and slLookAt, each over a slLoadMatrix that the
 * baseline passes make alone. */
static void
_cost_heavy(void)
{
	static FIXED start[4][3] = {
		{ 0x0000DDB8, 0x00000000, (FIXED)0xFFFF8008 }, { 0x00000000, 0x00018000, 0x00000000 },
		{ 0x00007FF8, 0x00000000, 0x0000DDB8 }, { 0x000A0000, (FIXED)0xFFFC0000, 0x00030000 }
	};
	static FIXED camera[TEST_POINT_VALUES] = { 0x000A0000, 0x00140000, 0x001E0000 };
	static FIXED target[TEST_POINT_VALUES] = { (FIXED)0xFFFB0000, 0x00070000, 0x00640000 };
	static const char * const names[] = { "load", "inverse", "lookat" };
	const uint8_t mask = cpu_intc_mask_get();

	for (uint32_t which = 0; which < TEST_HEAVY_PASSES; which++) {
		cpu_perf_t perf;

		_start_state();
		cpu_intc_mask_set(TEST_COST_MASK);
		cpu_perf_clear(&perf);
		cpu_perf_start(&perf);
		for (uint32_t i = 0; i < TEST_HEAVY_ITERATIONS; i++) {
			slLoadMatrix(start);
			if (which == 1) {
				slInversMatrix();
			} else if (which == 2) {
				slLookAt(camera, target, (ANGLE)0x1000);
			}
		}
		cpu_perf_stop(&perf);
		cpu_intc_mask_set(mask);
		printf("heavy %s %lu %lu %u\n", names[which], (unsigned long)TEST_HEAVY_ITERATIONS,
		    (unsigned long)cpu_perf_ticks_get(&perf), (unsigned int)perf.clock_div);
	}
}

int
main(void)
{
	FIXED m[4][3];

	slInitSystem(TEST_TV_320X224, NULL, TEST_FRAMES);

	for (uint32_t i = 0; i < TEST_WARM_UP; i++) {
		slSynch();
	}

	/* The stack: each record calls its function three times in a row from the start. */
	_start_state();
	const bool pop1 = slPopMatrix();
	const bool pop2 = slPopMatrix();
	const bool pop3 = slPopMatrix();
	_print_returns("slPopMatrix", pop1, pop2, pop3);

	_start_state();
	const bool push1 = slPushMatrix();
	const bool push2 = slPushMatrix();
	const bool push3 = slPushMatrix();
	_print_returns("slPushMatrix", push1, push2, push3);

	_start_state();
	const bool unit1 = slPushUnitMatrix();
	const bool unit2 = slPushUnitMatrix();
	const bool unit3 = slPushUnitMatrix();
	_print_returns("slPushUnitMatrix", unit1, unit2, unit3);

	/* Reading and resetting a matrix. */
	_start_state();
	slGetMatrix(m);
	_print_values("slGetMatrix", &m[0][0], TEST_MATRIX_VALUES);

	_start_state();
	for (uint32_t i = 0; i < TEST_MATRIX_VALUES; i++) {
		(&m[0][0])[i] = TEST_FIXED(i + 1);
	}
	slUnitMatrix(m);
	_print_values("slUnitMatrix", &m[0][0], TEST_MATRIX_VALUES);

	_start_state();
	for (uint32_t i = 0; i < TEST_MATRIX_VALUES; i++) {
		(&m[0][0])[i] = TEST_FIXED(i + 1);
	}
	slUnitAngle(m);
	_print_values("slUnitAngle", &m[0][0], TEST_MATRIX_VALUES);

	/* slLoadMatrix and slTransposeMatrix: the rows 1 2 3; 4 5 6; 7 8 9; 10 11 12. */
	_start_state();
	for (uint32_t i = 0; i < TEST_MATRIX_VALUES; i++) {
		(&m[0][0])[i] = TEST_FIXED(i + 1);
	}
	slLoadMatrix(m);
	_print_current("slLoadMatrix");

	_start_state();
	slLoadMatrix(m);
	slTransposeMatrix();
	_print_current("slTransposeMatrix");

	/* The transforms, on the unit matrix a program starts with. */
	_start_state();
	slTranslate(TEST_FIXED(10.0), TEST_FIXED(-4.0), TEST_FIXED(3.5));
	_print_current("slTranslate");

	_start_state();
	slScale(TEST_FIXED(2.0), TEST_FIXED(0.5), TEST_FIXED(3.0));
	_print_current("slScale");

	_start_state();
	slRotX(DEGtoANG(30.0));
	_print_current("slRotX");

	_start_state();
	slRotY(DEGtoANG(30.0));
	_print_current("slRotY");

	_start_state();
	slRotZ(DEGtoANG(30.0));
	_print_current("slRotZ");

	_start_state();
	slRotAX(TEST_FIXED(0.0), TEST_FIXED(0.0), TEST_FIXED(1.0), DEGtoANG(30.0));
	_print_current("slRotAX");

	/* slInversMatrix's record: after slTranslate(10, -4, 3) and slRotY(30 degrees). */
	_start_state();
	slTranslate(TEST_FIXED(10.0), TEST_FIXED(-4.0), TEST_FIXED(3.0));
	slRotY(DEGtoANG(30.0));
	slInversMatrix();
	_print_current("slInversMatrix");

	/* slUnitTranslate's record: after slTranslate(7, -2, 5.5) and slRotZ(45 degrees). */
	_start_state();
	slTranslate(TEST_FIXED(7.0), TEST_FIXED(-2.0), TEST_FIXED(5.5));
	slRotZ(DEGtoANG(45.0));
	slUnitTranslate(CURRENT);
	_print_current("slUnitTranslate");

	/* slCalcPoint's record: three calls on the unit matrix, each written through out. */
	FIXED out[TEST_POINT_VALUES];

	_start_state();
	slCalcPoint(TEST_FIXED(1.0), TEST_FIXED(2.0), TEST_FIXED(3.0), out);
	_print_values("slCalcPoint1", out, TEST_POINT_VALUES);
	slCalcPoint(TEST_FIXED(-1.5), TEST_FIXED(0.5), TEST_FIXED(4.0), out);
	_print_values("slCalcPoint2", out, TEST_POINT_VALUES);
	slCalcPoint(TEST_FIXED(0.1), TEST_FIXED(-0.2), TEST_FIXED(0.3), out);
	_print_values("slCalcPoint3", out, TEST_POINT_VALUES);

	/* math.md's #256 cases for slLookAt, in its order: the setup, then slLookAt(camera, target, angle); the
	 * camera and target in units. */
	static const struct {
		float cam[3];
		float target[3];
		uint16_t angle;
		bool turned;	/* the setup turns and moves the matrix first: slRotZ(30 degrees), slTranslate(1, 2, 3) */
	} lookat_cases[] = {
		{ { 0.0f, 0.0f, -100.0f }, { 50.0f, 0.0f, 0.0f }, 0x0000, false },
		{ { 10.0f, 20.0f, 30.0f }, { -5.0f, 7.0f, 100.0f }, 0x1000, false },
		{ { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 100.0f }, 0x0000, false },
		{ { 3.5f, -2.25f, -50.0f }, { 1.5f, 4.75f, 60.0f }, 0xE000, false },
		{ { 0.0f, 100.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, 0x0000, false },
		{ { 0.0f, 0.0f, -100.0f }, { 50.0f, 0.0f, 0.0f }, 0x0000, true },
	};

	for (uint32_t k = 0; k < sizeof(lookat_cases) / sizeof(lookat_cases[0]); k++) {
		FIXED cam[TEST_POINT_VALUES];
		FIXED target[TEST_POINT_VALUES];
		char name[TEST_NAME_LENGTH];

		for (uint32_t i = 0; i < TEST_POINT_VALUES; i++) {
			cam[i] = TEST_FIXED(lookat_cases[k].cam[i]);
			target[i] = TEST_FIXED(lookat_cases[k].target[i]);
		}
		_start_state();
		if (lookat_cases[k].turned) {
			slRotZ(DEGtoANG(30.0));
			slTranslate(TEST_FIXED(1.0), TEST_FIXED(2.0), TEST_FIXED(3.0));
		}
		slLookAt(cam, target, (ANGLE)lookat_cases[k].angle);
		snprintf(name, sizeof(name), "slLookAt#%lu", (unsigned long)k);
		_print_current(name);
	}

	/* math.md's #256 cases for slInversMatrix: each loads the matrix its "before" words give, then inverts. */
	static const FIXED inverse_cases[][TEST_MATRIX_VALUES] = {
		{ 0x0000DDB8, 0x00000000, (FIXED)0xFFFF8008, 0x00000000, 0x00010000, 0x00000000,
		  0x00007FF8, 0x00000000, 0x0000DDB8, 0x000A0000, (FIXED)0xFFFC0000, 0x00030000 },
		{ 0x0000DDB8, 0x00007FF8, 0x00000000, (FIXED)0xFFFF8008, 0x0000DDB8, 0x00000000,
		  0x00000000, 0x00000000, 0x00010000, 0x00000000, 0x00000000, 0x00000000 },
		{ 0x00020000, 0x00000000, 0x00000000, 0x00000000, 0x00008000, 0x00000000,
		  0x00000000, 0x00000000, 0x00040000, 0x000A0000, (FIXED)0xFFFC0000, 0x00030000 },
		{ 0x0003D254, 0x0000F72F, 0x0002EA88, 0x0001DB23, 0x00020033, (FIXED)0xFFFCA35E,
		  0x000350B7, 0x0002EBBE, (FIXED)0xFFFFE154, 0x003E06F9, (FIXED)0xFF90A940, (FIXED)0xFFCB938C },
		{ 0x000118A4, 0x0001284B, 0x000141B8, (FIXED)0xFFFD4C7D, 0x00009970, (FIXED)0xFFFE94B9,
		  0x00005FFF, (FIXED)0xFFFCCCE5, 0x00037EEB, (FIXED)0xFF4984A6, 0x00B5D6CB, 0x0006B7C5 },
	};

	for (uint32_t k = 0; k < sizeof(inverse_cases) / sizeof(inverse_cases[0]); k++) {
		char name[TEST_NAME_LENGTH];

		_start_state();
		for (uint32_t i = 0; i < TEST_MATRIX_VALUES; i++) {
			(&m[0][0])[i] = inverse_cases[k][i];
		}
		slLoadMatrix(m);
		slInversMatrix();
		snprintf(name, sizeof(name), "slInversMatrix#%lu", (unsigned long)(k + 1));
		_print_current(name);
	}

	for (uint32_t k = 0; k < sizeof(_record_sets) / sizeof(_record_sets[0]); k++) {
		_records_run(&_record_sets[k]);
	}

	_cost();
	_cost_heavy();

	printf("done\n");

	while (true) {
	}

	return 0;
}
