/**
 *    Name:         main.c
 *    Description:  libsgl's math module against spec/sgl/math.md (#18): each case makes the calls of one of
 *                  math.md's records, from the state a program starts in, and prints what the record shows (the
 *                  matrix read back, the values returned, what was written through a pointer) over the master's
 *                  SCI; sgl_math.py reads them from --sci-out and compares them with the records.
 *    Version:      0.1.1
 *    Created:      28-11-2026
 *    Modified:     30-11-2026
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
 */

#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#include <sgl.h>

/* toFIXED as math.md's records use it: slCalcPoint's record gives toFIXED(-0.2) as FFFFCCCD and toFIXED(0.1)
 * as 00001999, the value times 65536 cut towards zero, which C's conversion does. */
#define TEST_FIXED(x)		((FIXED)((x) * 65536.0))

/* DEGtoANG as the records use it. //? Its value is not in spec/ (SaturnRingLib doesn't use the macro, so
 * interface.json doesn't have it, #256): the degrees times 65536 / 360, cut towards zero, is read here. */
#define TEST_ANGLE(d)		((ANGLE)((d) * 65536.0 / 360.0))

#define TEST_MATRIX_VALUES	12
#define TEST_POINT_VALUES	3
#define TEST_NAME_LENGTH	24

/* The start of the records' probe program: slInitSystem's arguments are system.md's m224 run's (TV_320x224, which
 * interface.json doesn't name, no textures, a frame count of 1), and the 8 frames are spec/README.md's. */
#define TEST_TV_320X224		0x0000
#define TEST_FRAMES		1
#define TEST_WARM_UP		8

/* The math module's state, which each case starts from as a program starts (math_internal.h). */
extern uint32_t _sgl_matrix_level;
#define TEST_START_LEVEL	1

static void
_start_state(void)
{
	_sgl_matrix_level = 0;
	slUnitMatrix(CURRENT);
	_sgl_matrix_level = TEST_START_LEVEL;
	slUnitMatrix(CURRENT);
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
	slRotX(TEST_ANGLE(30.0));
	_print_current("slRotX");

	_start_state();
	slRotY(TEST_ANGLE(30.0));
	_print_current("slRotY");

	_start_state();
	slRotZ(TEST_ANGLE(30.0));
	_print_current("slRotZ");

	_start_state();
	slRotAX(TEST_FIXED(0.0), TEST_FIXED(0.0), TEST_FIXED(1.0), TEST_ANGLE(30.0));
	_print_current("slRotAX");

	/* slInversMatrix's record: after slTranslate(10, -4, 3) and slRotY(30 degrees). */
	_start_state();
	slTranslate(TEST_FIXED(10.0), TEST_FIXED(-4.0), TEST_FIXED(3.0));
	slRotY(TEST_ANGLE(30.0));
	slInversMatrix();
	_print_current("slInversMatrix");

	/* slUnitTranslate's record: after slTranslate(7, -2, 5.5) and slRotZ(45 degrees). */
	_start_state();
	slTranslate(TEST_FIXED(7.0), TEST_FIXED(-2.0), TEST_FIXED(5.5));
	slRotZ(TEST_ANGLE(45.0));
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
			slRotZ(TEST_ANGLE(30.0));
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

	printf("done\n");

	while (true) {
	}

	return 0;
}
