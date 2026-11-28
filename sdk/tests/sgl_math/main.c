/**
 *    Name:         main.c
 *    Description:  libsgl's math module against spec/sgl/math.md (#18): each case makes the calls of one of
 *                  math.md's records, from the state a program starts in, and prints what the record shows (the
 *                  matrix read back, the values returned, what was written through a pointer) over the master's
 *                  SCI; sgl_math.py reads them from --sci-out and compares them with the records.
 *    Version:      0.1.0
 *    Created:      28-11-2026
 *    Modified:     28-11-2026
 *    Author:       Sebastian Toyos
 *
 *    A line is "<case> <hex>": the matrix as its 12 FIXED in row order, or what was written through the
 *    pointer, eight hex digits a value, as math.md writes its records; or "<case> ret <v> <v>..." for values
 *    returned. The cases whose arguments math.md doesn't give (slMultiMatrix's probe_mat, slCalcVector's
 *    src1..src3, slLookAt's cam and tgt, slConvert3Dto2DFX's pos) are not here.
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

	printf("done\n");

	while (true) {
	}

	return 0;
}
