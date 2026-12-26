/**
 *    Name:         cxx_a.cpp
 *    Description:  The C++ overlay test's overlay CXXA (#1058), its first file: it calls its copies of what
 *                  cxx_test.h shares, and gives the resident code an object of its own, made with new.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 */

#include "cxx_test.h"

void
cxx_a_where(cxx_test_where_t &where)
{
	cxx_test_where(where);
}

void
cxx_a_run(cxx_test_counts_t &counts)
{
	cxx_test_run(counts);
}

uint32_t
cxx_a_new(uint32_t x)
{
	cxx_test_base *const object = new cxx_test_object<0xA0>;
	const uint32_t twice = cxx_resident_twice(*object, x);

	delete static_cast<cxx_test_object<0xA0> *>(object);

	return twice;
}
