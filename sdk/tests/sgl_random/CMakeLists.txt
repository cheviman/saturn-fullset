# Name:         CMakeLists.txt
# Description:  slRandom (#774): sgl_random on libsgl, and its two controls, each linking a copy of a source of libsgl's
#               with one thing broken, made at configure time as sgl_window's are (a source without the text stops the
#               configure): sgl_random_step, whose slInitSystem moves the generator four steps and not five, and
#               sgl_random_carry, whose slRandom loses the rounding's carry. sdk/tests/sgl_random.py runs all three.
# Version:      0.1.1
# Created:      25-12-2026
# Modified:     29-12-2026 (0.1.1: libjanus/scu for the scu-internal.h of the system.c copied, #1154),
#               25-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/sgl_random -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(sgl_random LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

set(_libsgl "${SATURN_SDK}/janus/libsgl")

set(_step_source system.c)
set(_step_from "#define SGL_RANDOM_INIT_STEPS	5\n")
set(_step_to "#define SGL_RANDOM_INIT_STEPS	4 /* sgl_random_step */\n")
set(_carry_source list.c)
set(_carry_from "	return (FIXED)lcg_unit_next(&_sgl_random);\n")
set(_carry_to "	return (FIXED)lcg_next(&_sgl_random); /* sgl_random_carry */\n")

saturn_add_disc(sgl_random
	SOURCES main.c
	LIBRARIES sgl
	IP_TITLE "SATURN-FULLSET SGL RANDOM"
)
target_compile_options(sgl_random PRIVATE -Werror)

foreach(_name IN ITEMS step carry)
	set(_source "${_libsgl}/${_${_name}_source}")
	file(READ "${_source}" _text)
	set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_source}")
	string(FIND "${_text}" "${_${_name}_from}" _at)
	if(_at EQUAL -1)
		message(FATAL_ERROR "sgl_random_${_name}: ${_source} has no '${_${_name}_from}' to change")
	endif()
	string(REPLACE "${_${_name}_from}" "${_${_name}_to}" _text "${_text}")
	# file(CONFIGURE) and not file(WRITE), which ends the lines with CR LF on Windows (tests/file).
	file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/${_name}.c" CONTENT "${_text}" @ONLY)
	saturn_add_disc(sgl_random_${_name}
		SOURCES main.c "${CMAKE_CURRENT_BINARY_DIR}/${_name}.c"
		LIBRARIES sgl
		IP_TITLE "SATURN-FULLSET SGL RANDOM"
	)
	target_include_directories(sgl_random_${_name} PRIVATE "${_libsgl}" "${SATURN_SDK}/janus/libjanus/scu")
endforeach()
