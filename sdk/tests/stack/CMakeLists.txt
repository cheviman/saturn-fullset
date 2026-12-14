# Name:         CMakeLists.txt
# Description:  The stack guard's test discs (#194): main.c built seven times, a recursion without end on the
#               master (stack_overflow) and on the slave (stack_slave), the same recursion within the stack
#               (stack_within, the control), and one that ends past the stack's end with the guard (stack_past)
#               and without it (stack_unguarded, the test's own control, #377), and that one on the stack the
#               start's description gives main (stack_given) and with the guard at the IP's (stack_given_ip, #663).
#               Four more on the SGL face (#746): libsgl's start's stack end with the default work area (stack_sgl)
#               and with the program's own TransList and MasterStack (stack_sgl_moved), and its controls, libsgl's
#               start without stack_end (stack_sgl_no_end) and the guard at TransList (stack_sgl_list).
#               tests/stack.py builds them and reads each one's --sci-out.
# Version:      0.4.0
# Created:      27-11-2026
# Modified:     30-11-2026
#               13-12-2026 (0.3.0: stack_given and stack_given_ip, #663)
#               14-12-2026 (0.4.0: the SGL face's four, #746)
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

# main.c's STACK_TEST_CASE values, in its order. The stacks are the defaults, the test is of those, but for the last
# two discs', whose start's description gives main its own (main.c's GIVEN_*).
set(_case 0)
foreach(_disc IN ITEMS stack_overflow stack_within stack_slave stack_past stack_unguarded stack_given stack_given_ip)
	saturn_add_disc(${_disc}
		SOURCES main.c
		IP_TITLE "SATURN-FULLSET STACK"
	)
	target_compile_definitions(${_disc} PRIVATE STACK_TEST_CASE=${_case})
	math(EXPR _case "${_case} + 1")
endforeach()

# The SGL face's (#746), main.c's STACK_TEST_SGL to STACK_TEST_SGL_LIST: programs on libsgl, whose start is libsgl's
# description (start.c). stack_sgl_moved takes libsgl's work area from its source with its own TransList and
# MasterStack (sgl_moved.c), and stack_sgl_no_end libsgl's start from its source too, as it was before #746: the
# description with no stack_end. That copy is made from start.c at configure time and linked in place of the
# library's start.o, and a start.c without the line stops the configure: the control follows the real code, as
# sgl_events_open_control's does.
set(_libsgl "${SATURN_SDK}/janus/libsgl")
set(_start_source "${_libsgl}/start.c")
file(READ "${_start_source}" _start)
set(_stack_end ".stack_end = &_sgl_master_stack_end,")
string(FIND "${_start}" "${_stack_end}" _at)
if(_at EQUAL -1)
	message(FATAL_ERROR "stack_sgl_no_end: ${_start_source} has no '${_stack_end}' to take out")
endif()
string(REPLACE "${_stack_end}" "/* stack_sgl_no_end: no stack_end, as before #746 */" _start "${_start}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_start_source}")
# file(CONFIGURE) and not file(WRITE), which ends the lines with CR LF on Windows (tests/file).
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/start_no_end.c" CONTENT "${_start}" @ONLY NEWLINE_STYLE UNIX)

foreach(_disc IN ITEMS stack_sgl stack_sgl_moved stack_sgl_no_end stack_sgl_list)
	set(_sources main.c)
	if(_disc STREQUAL "stack_sgl_moved")
		list(APPEND _sources sgl_moved.c)
	elseif(_disc STREQUAL "stack_sgl_no_end")
		list(APPEND _sources "${CMAKE_CURRENT_BINARY_DIR}/start_no_end.c")
	endif()
	saturn_add_disc(${_disc}
		SOURCES ${_sources}
		LIBRARIES sgl
		IP_TITLE "SATURN-FULLSET STACK"
	)
	target_include_directories(${_disc} PRIVATE "${_libsgl}")
	target_compile_definitions(${_disc} PRIVATE STACK_TEST_CASE=${_case})
	math(EXPR _case "${_case} + 1")
endforeach()
