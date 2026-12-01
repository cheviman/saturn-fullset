/**
 *    Name:         main.cxx
 *    Description:  janus.h in a C++ program under C++20 and C++17 (#339): builds fix16_mat33_t from nine values
 *                  and from three rows (#354) with its constructors, and prints its rows over the master's SCI; fix16_mat33_cxx.py builds the
 *                  disc twice, -std=c++20 and the SDK's -std=c++17, each with -Wsystem-headers, checks the
 *                  compiles' warnings, runs both on the native emulator with --sci-out and checks that every value
 *                  is in its place.
 *    Version:      0.2.0
 *    Created:      30-11-2026
 *    Modified:     01-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The lines are "std <__cplusplus>", then "<name> <row 0> <row 1> <row 2>", each row three raw fix16 words of
 *    eight hex digits run together. The nine values are all different, so an element in another's place shows.
 *    "runtime" is built from values the compiler can't know (read through a volatile pointer), "constant" by the
 *    constexpr constructor at compile time (a constexpr object), and "from_double" by from_double, which calls it.
 *    "rows" and "rows_constant" are built from three fix16_vec3_t rows (#354), the first from the same volatile
 *    values, the second at compile time.
 */

#include <stdint.h>
#include <stdio.h>

#include <janus.h>

/* Nine values, 1.0 to 9.0 by rows plus a part of a step each, so no two are the same and none is a byte
 * pattern of another: m<row><column>. */
#define TEST_M00	0x00010001L
#define TEST_M01	0x00020002L
#define TEST_M02	0x00030003L
#define TEST_M10	0x00040004L
#define TEST_M11	0x00050005L
#define TEST_M12	0x00060006L
#define TEST_M20	0x00070007L
#define TEST_M21	0x00080008L
#define TEST_M22	0x00090009L

#define TEST_ELEMENTS	9U

static int32_t _values[TEST_ELEMENTS] = {
	TEST_M00, TEST_M01, TEST_M02,
	TEST_M10, TEST_M11, TEST_M12,
	TEST_M20, TEST_M21, TEST_M22,
};

static constexpr fix16_mat33_t _constant{
	fix16_t{TEST_M00}, fix16_t{TEST_M01}, fix16_t{TEST_M02},
	fix16_t{TEST_M10}, fix16_t{TEST_M11}, fix16_t{TEST_M12},
	fix16_t{TEST_M20}, fix16_t{TEST_M21}, fix16_t{TEST_M22}};

static constexpr fix16_mat33_t _rows_constant{
	fix16_vec3_t{fix16_t{TEST_M00}, fix16_t{TEST_M01}, fix16_t{TEST_M02}},
	fix16_vec3_t{fix16_t{TEST_M10}, fix16_t{TEST_M11}, fix16_t{TEST_M12}},
	fix16_vec3_t{fix16_t{TEST_M20}, fix16_t{TEST_M21}, fix16_t{TEST_M22}}};

static void
_print(const char *name, const fix16_mat33_t& m)
{
	printf("%s", name);
	for (uint32_t r = 0; r < FIX16_MAT33_ROWS; r++) {
		printf(" %08lX%08lX%08lX", (unsigned long)(uint32_t)m.row[r].x.value,
		    (unsigned long)(uint32_t)m.row[r].y.value, (unsigned long)(uint32_t)m.row[r].z.value);
	}
	printf("\n");
}

int
main()
{
	volatile const int32_t * const v = _values;

	const fix16_mat33_t runtime{
		fix16_t{v[0]}, fix16_t{v[1]}, fix16_t{v[2]},
		fix16_t{v[3]}, fix16_t{v[4]}, fix16_t{v[5]},
		fix16_t{v[6]}, fix16_t{v[7]}, fix16_t{v[8]}};

	const fix16_vec3_t row0{fix16_t{v[0]}, fix16_t{v[1]}, fix16_t{v[2]}};
	const fix16_vec3_t row1{fix16_t{v[3]}, fix16_t{v[4]}, fix16_t{v[5]}};
	const fix16_vec3_t row2{fix16_t{v[6]}, fix16_t{v[7]}, fix16_t{v[8]}};
	const fix16_mat33_t rows{row0, row1, row2};

	/* 1.0000153 is 65537 steps: from_double's values are TEST_M00 to TEST_M22, worked out at compile time. */
	const fix16_mat33_t from_double = fix16_mat33_t::from_double(
	    1.0000152587890625, 2.000030517578125, 3.0000457763671875,
	    4.00006103515625, 5.0000762939453125, 6.000091552734375,
	    7.0001068115234375, 8.00012207031250, 9.0001373291015625);

	printf("std %ld\n", (long)__cplusplus);
	_print("runtime", runtime);
	_print("constant", _constant);
	_print("from_double", from_double);
	_print("rows", rows);
	_print("rows_constant", _rows_constant);
	printf("done\n");

	while (true) {
	}

	return 0;
}
