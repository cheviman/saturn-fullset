/**
 *    Name:         cxx_a_second.cpp
 *    Description:  The C++ overlay test's overlay CXXA (#1058), its second file, which must find the same copies as the
 *                  first: an overlay's files share one of each, as C++ asks.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 */

#include "cxx_test.h"

void
cxx_a_where_second(cxx_test_where_t &where)
{
	cxx_test_where(where);
}
