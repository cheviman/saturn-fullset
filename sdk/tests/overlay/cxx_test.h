/**
 *    Name:         cxx_test.h
 *    Description:  What the C++ overlay test's resident code and its two overlays share (#1058): an inline function, a
 *                  template, a class whose virtual table every file that uses it makes, and an inline variable. In a
 *                  program without overlays each has one copy; here the resident code has its own and so has each
 *                  overlay.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef OVERLAY_CXX_TEST_H
#define OVERLAY_CXX_TEST_H

#include <cstdint>

// What each static variable starts with, so a count says how many calls came to its copy.
#define CXX_TEST_INLINE_FIRST	0x100UL
#define CXX_TEST_TEMPLATE_FIRST	0x200UL
#define CXX_TEST_VARIABLE_FIRST	0x300UL
#define CXX_TEST_MEMBER_FIRST	0x400UL

// Not inlined, so each side calls a copy that has an address.
inline uint32_t __attribute__((noinline))
cxx_test_inline(uint32_t x)
{
	static uint32_t count = CXX_TEST_INLINE_FIRST;

	count += x;

	return count;
}

template<typename T>
T __attribute__((noinline))
cxx_test_template(T x)
{
	static T count = CXX_TEST_TEMPLATE_FIRST;

	count += x;

	return count;
}

inline uint32_t cxx_test_variable = CXX_TEST_VARIABLE_FIRST;

template<typename T>
struct cxx_test_member {
	static T value;
};

template<typename T>
T cxx_test_member<T>::value = CXX_TEST_MEMBER_FIRST;

// All its functions are inline, so no file is the one with its virtual table: each that makes an object has it.
struct cxx_test_base {
	virtual uint32_t which(uint32_t x) = 0;
	virtual uint32_t __attribute__((noinline)) twice(uint32_t x) { return which(x) * 2; }
};

template<uint32_t N>
struct cxx_test_object final : cxx_test_base {
	uint32_t which(uint32_t x) override { return N + x; }
};

// Where one side's copies are.
struct cxx_test_where_t {
	const void *function;
	const void *instance;
	const void *variable;
	const void *member;
	const void *vtable;
	const void *where;
};

// Shared too: each side has its own, which names its own copies.
inline void __attribute__((noinline))
cxx_test_where(cxx_test_where_t &where)
{
	static cxx_test_object<1> object;

	where.function = reinterpret_cast<const void *>(&cxx_test_inline);
	where.instance = reinterpret_cast<const void *>(&cxx_test_template<uint32_t>);
	where.variable = &cxx_test_variable;
	where.member = &cxx_test_member<uint32_t>::value;
	// An object's first word is its virtual table's address (the Itanium C++ ABI, 2.4).
	where.vtable = *reinterpret_cast<const void *const *>(&object);
	where.where = reinterpret_cast<const void *>(&cxx_test_where);
}

// What a side's call to each of its copies with 1 gives.
struct cxx_test_counts_t {
	uint32_t function;
	uint32_t instance;
	uint32_t variable;
	uint32_t member;
};

// The overlays' entries: plain functions, which are the only ones the resident code can call. CXXA has two files.
extern void cxx_a_where(cxx_test_where_t &where);
extern void cxx_a_where_second(cxx_test_where_t &where);
extern void cxx_a_run(cxx_test_counts_t &counts);
extern uint32_t cxx_a_new(uint32_t x);
extern void cxx_b_where(cxx_test_where_t &where);
extern void cxx_b_run(cxx_test_counts_t &counts);

// The resident code's, which CXXA calls with an object of its own.
extern uint32_t cxx_resident_twice(cxx_test_base &object, uint32_t x);

// One call to each copy of the side that calls this.
static inline void
cxx_test_run(cxx_test_counts_t &counts)
{
	counts.function = cxx_test_inline(1);
	counts.instance = cxx_test_template<uint32_t>(1);
	counts.variable = ++cxx_test_variable;
	counts.member = ++cxx_test_member<uint32_t>::value;
}

#endif /* OVERLAY_CXX_TEST_H */
