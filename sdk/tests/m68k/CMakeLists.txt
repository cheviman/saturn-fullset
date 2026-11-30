# Name:         CMakeLists.txt
# Description:  The 68000 test's project: a 68000 program that counts in sound RAM, built by
#               saturn_add_m68k_program, embedded in two SH-2 discs, one that starts it with SNDON and
#               the control that doesn't. sdk/tests/m68k_counter.py configures it and runs both.
# Version:      0.1.1
# Created:      21-11-2026
# Modified:     30-11-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/m68k -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(m68k_counter LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_m68k_program(counter
	SOURCES vectors.sx counter.c
)

foreach(_sndon IN ITEMS 1 0)
	if(_sndon)
		set(_disc m68k_counter)
	else()
		set(_disc m68k_counter_control)
	endif()
	saturn_add_disc(${_disc}
		SOURCES main.c
		IP_TITLE "SATURN-FULLSET M68K"
	)
	target_compile_definitions(${_disc} PRIVATE M68K_TEST_SNDON=${_sndon})
	saturn_embed_m68k_program(${_disc} counter)
endforeach()
