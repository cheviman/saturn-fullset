# Name:         CMakeLists.txt
# Description:  The test project of the VDP1's time (#1178): main.c with the performance meter, with libjanus alone,
#               and the discs that only nm reads. sdk/tests/vdp1_time.py configures it, runs the first two and
#               checks all four.
# Version:      0.1.0
# Created:      29-12-2026
# Modified:     29-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/vdp1_time -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(vdp1_time LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

function(_disc name)
	cmake_parse_arguments(PARSE_ARGV 1 arg "" "" "LIBRARIES;DEFINES")
	set(_libraries "")
	if(arg_LIBRARIES)
		set(_libraries LIBRARIES ${arg_LIBRARIES})
	endif()
	saturn_add_disc(${name}
		SOURCES main.c
		${_libraries}
		IP_TITLE "SATURN-FULLSET VDP1 TIME"
	)
	target_compile_definitions(${name} PRIVATE ${arg_DEFINES})
endfunction()

_disc(vdp1_time LIBRARIES meter DEFINES TEST_METER=1)
_disc(vdp1_time_alone)
# For nm: a program that asks for no figure links none of it, and the meter's text on dbgio does link dbgio.
_disc(vdp1_time_none DEFINES TEST_NONE=1)
_disc(vdp1_time_dbgio LIBRARIES meter DEFINES TEST_METER=1 TEST_METER_DBGIO=1)
