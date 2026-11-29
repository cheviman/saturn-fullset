/**
 *    Name:         main.cxx
 *    Description:  gamemath's C++ fix16_vec3_t::start_normalization and end_normalization on the SH-2 (#304): each
 *                  case's vector goes through the pair with other work between its two halves, and the program
 *                  prints the vector, what it held between the halves and the unit vector over the master's SCI;
 *                  fix16_vec3_cxx.py reads them from --sci-out and checks them against the same vector's direction
 *                  in floating point.
 *    Version:      0.1.0
 *    Created:      29-11-2026
 *    Modified:     29-11-2026
 *    Author:       Sebastian Toyos
 *
 *    A line is "<case> <x><y><z> <between> <unit>": the vector, the vector between start_normalization and
 *    end_normalization, and the unit vector, as the raw fix16 words, eight hex digits each (a vector is its three
 *    words run together). The cases are sdk/tests/fix16_vec3's: lengths under 181, the lengths around 181, 1000
 *    and 30000 #304 names, components of one step, the zero vector and components near +-32768.
 *
 *    Built twice (CMakeLists.txt). The control, FIX16_VEC3_CXX_CONTROL, runs the pair as Janus had it before #304,
 *    libyaul's: the start divides 1.0 by length() in fix16 through the DIVU and leaves the vector as it is, the end
 *    multiplies each component by that quotient. Its reciprocal keeps 16 bits minus the length's integer bits, so
 *    the unit check must fail around 181, 1000 and 30000.
 */

#include <cstdint>
#include <cstdio>

#include <janus.h>

#include <gamemath/fix16/fix16_vec3.h>

// fix16's most negative value, -32768.0, and its largest, 32767.99998: as raw words, since +32768.0 has no fix16.
#define TEST_FIX16_MIN		INT32_MIN
#define TEST_FIX16_MAX		INT32_MAX

// The work between the halves: the SH7604's DIVU divides for 39 cycles after it is started, and the CPU runs
// meanwhile what does not access it (SH7604 Hardware Manual, 10.3.1, p.292, and 10.4.1, p.293). A loop of this
// many steps over a volatile counter takes longer than that, and touches no DIVU register.
#define TEST_DIVU_CYCLES	39

namespace {

struct test_case_t {
	const char *name;
	fix16_vec3_t v;
};

constexpr fix16_vec3_t
_raw(int32_t x, int32_t y, int32_t z)
{
	return fix16_vec3_t{fix16_t{x}, fix16_t{y}, fix16_t{z}};
}

const test_case_t _cases[] = {
	// Under 181. scene.h's short target (0, 50, 100), 111.8 long; a 3-4-5 at 50; 173.2.
	{ "short_target",	fix16_vec3_t::from_double(0.0, 50.0, 100.0) },
	{ "len50",		fix16_vec3_t::from_double(30.0, 40.0, 0.0) },
	{ "len173",		fix16_vec3_t::from_double(100.0, -100.0, 100.0) },
	{ "len180",		fix16_vec3_t::from_double(180.0, 20.0, -5.0) },
	// Around 181, where the squared length passes 32767.
	{ "len181_axis",	fix16_vec3_t::from_double(181.0, 0.0, 0.0) },
	{ "len181_diag",	fix16_vec3_t::from_double(104.5, 104.5, 104.5) },
	{ "len181_xy",		fix16_vec3_t::from_double(-128.0, 128.0, 0.0) },
	{ "len182",		fix16_vec3_t::from_double(0.0, -182.0, 0.5) },
	// scene.h's camera at (0, 100, 200) looking at the origin, 223.6.
	{ "scene_origin",	fix16_vec3_t::from_double(0.0, 100.0, 200.0) },
	// Around 1000.
	{ "len1000_xy",		fix16_vec3_t::from_double(600.0, -800.0, 0.0) },
	{ "len1000_diag",	fix16_vec3_t::from_double(577.35, 577.35, -577.35) },
	{ "len1000_odd",	fix16_vec3_t::from_double(-123.456, 987.654, 65.4321) },
	// Around 30000.
	{ "len30000_xy",	fix16_vec3_t::from_double(18000.0, 24000.0, 0.0) },
	{ "len30000_diag",	fix16_vec3_t::from_double(-17320.5, 17320.5, 17320.5) },
	{ "len30000_axis",	fix16_vec3_t::from_double(0.0, 0.0, -30000.0) },
	// The ends: one step's components, a small odd vector, fix16's extremes (their length does not fit fix16:
	// up to 32768 * sqrt(3)), and the zero vector.
	{ "steps",		_raw(3, -4, 0) },
	{ "small",		fix16_vec3_t::from_double(0.001, -0.002, 0.002) },
	{ "max_diag",		_raw(TEST_FIX16_MAX, TEST_FIX16_MAX, TEST_FIX16_MAX) },
	{ "min_axis",		_raw(TEST_FIX16_MIN, 0, 0) },
	{ "min_max",		_raw(TEST_FIX16_MIN, TEST_FIX16_MAX, 0) },
	{ "zero",		_raw(0, 0, 0) },
};

volatile uint32_t _between_steps;

#if defined(FIX16_VEC3_CXX_CONTROL)
// The pair before #304, libyaul's, as it was in fix16_vec3.h and c++/fix16_vec3.cxx.
void
_start(fix16_vec3_t &v)
{
	cpu_divu_fix16_set(1.0_fp, v.length());
}

void
_end(fix16_vec3_t &v)
{
	const fix16_t scale = fix16_t{cpu_divu_quotient_get()};

	v.x = fix16_mul(scale, v.x);
	v.y = fix16_mul(scale, v.y);
	v.z = fix16_mul(scale, v.z);
}
#else
void
_start(fix16_vec3_t &v)
{
	v.start_normalization();
}

void
_end(fix16_vec3_t &v)
{
	v.end_normalization();
}
#endif

void
_print_vec3(const fix16_vec3_t &v)
{
	std::printf("%08lX%08lX%08lX", (unsigned long)(uint32_t)v.x, (unsigned long)(uint32_t)v.y,
	    (unsigned long)(uint32_t)v.z);
}

} // namespace

int
main()
{
	for (const test_case_t &c : _cases) {
		fix16_vec3_t v = c.v;

		_start(v);

		const fix16_vec3_t between = v;

		for (uint32_t i = 0; i < TEST_DIVU_CYCLES; i++) {
			_between_steps = _between_steps + 1;
		}

		_end(v);

		std::printf("%s ", c.name);
		_print_vec3(c.v);
		std::printf(" ");
		_print_vec3(between);
		std::printf(" ");
		_print_vec3(v);
		std::printf("\n");
	}

	std::printf("done\n");

	while (true) {
	}

	return 0;
}
