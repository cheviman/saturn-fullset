/**
 *    Name:         cxx_b.cpp
 *    Description:  The C++ overlay test's overlay CXXB (#1058): the same shared names as CXXA, with copies of its own.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 */

#include "cxx_test.h"

void
cxx_b_where(cxx_test_where_t &where)
{
	cxx_test_where(where);
}

void
cxx_b_run(cxx_test_counts_t &counts)
{
	cxx_test_run(counts);
}
