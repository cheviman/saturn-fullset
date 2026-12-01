# Name:         CMakeLists.txt
# Description:  The stack guard's test discs (#194): main.c built five times, a recursion without end on the
#               master (stack_overflow) and on the slave (stack_slave), the same recursion within the stack
#               (stack_within, the control), and one that ends past the stack's end with the guard (stack_past)
#               and without it (stack_unguarded, the test's own control, #377).
#               tests/stack.py builds them and reads each one's --sci-out.
# Version:      0.2.0
# Created:      27-11-2026
# Modified:     30-11-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/stack -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(stack_guard LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# main.c's STACK_TEST_CASE values, in its order. The stacks are the defaults: the test is of those.
set(_case 0)
foreach(_disc IN ITEMS stack_overflow stack_within stack_slave stack_past stack_unguarded)
	saturn_add_disc(${_disc}
		SOURCES main.c
		IP_TITLE "SATURN-FULLSET STACK"
	)
	target_compile_definitions(${_disc} PRIVATE STACK_TEST_CASE=${_case})
	math(EXPR _case "${_case} + 1")
endforeach()
