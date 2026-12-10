# Name:         CMakeLists.txt
# Description:  The test of the C library's clocks on Janus (#498): time(), gettimeofday, timespec_get, clock_gettime
#               and clock_getres, with the RTC asked of the SMPC (clocks) and taken from the pads' INTBACK
#               (clocks_pads), and its control, with the clocks Janus had before, none. sdk/tests/clocks.py
#               configures it, runs the discs with --sci-out and checks the lines against the emulator's RTC.
# Version:      0.2.0
# Created:      08-12-2026
# Modified:     09-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/clocks -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(clocks LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# The RTC's seconds the monotonic clock is timed over (main.c's SPAN_SECONDS; clocks.py --span).
set(CLOCKS_SPAN_SECONDS 5 CACHE STRING "Seconds of the RTC the monotonic clock is timed over")

saturn_add_disc(clocks SOURCES main.c IP_TITLE "SATURN-FULLSET CLOCKS")
target_compile_options(clocks PRIVATE -Werror)
target_compile_definitions(clocks PRIVATE SPAN_SECONDS=${CLOCKS_SPAN_SECONDS})

saturn_add_disc(clocks_pads SOURCES main.c IP_TITLE "SATURN-FULLSET CLOCKS PADS")
target_compile_options(clocks_pads PRIVATE -Werror)
target_compile_definitions(clocks_pads PRIVATE CLOCKS_PADS SPAN_SECONDS=${CLOCKS_SPAN_SECONDS})

saturn_add_disc(clocks_control SOURCES main.c IP_TITLE "SATURN-FULLSET CLOCKS CONTROL")
target_compile_options(clocks_control PRIVATE -Werror)
target_compile_definitions(clocks_control PRIVATE CLOCKS_CONTROL SPAN_SECONDS=${CLOCKS_SPAN_SECONDS})
