/**
 *    Name:         cxx_frame.cpp
 *    Description:  A crash test's call through C++ built with -fexceptions (#397): GCC writes its unwind rows to
 *                  .eh_frame, with the personality and the LSDA in its CIE's augmentation ("zPLR")
 *    Version:      0.1.0
 *    Created:      01-12-2026
 *    Modified:     01-12-2026
 *    Author:       Sebastian Toyos
 *
 *    CMakeLists.txt builds it with -fexceptions. The guard's destructor is a cleanup GCC must run if function
 *    throws, so the function has an LSDA, which only a C++ frame with exceptions has.
 */

#include <stdint.h>

#include "level.h"

static volatile uint32_t _left;

namespace {

struct guard {
	~guard()
	{
		_left = _left + 1;
	}
};

}

extern "C" uint32_t LEVEL
cxx_call(uint32_t (*function)(uint32_t), uint32_t value)
{
	guard g;

	return function(value + 1) + _left;				// CXX: frame 3
}
