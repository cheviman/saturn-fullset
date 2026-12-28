# Name:         CMakeLists.txt
# Description:  The stdout test's project (#48, step 3): an SH-2 program whose master and slave write known texts
#               with printf, fprintf to stderr and puts, built three times: as the SDK leaves the SCIs, the control,
#               where each CPU clears its SCI's TE first, and with INTEGER_PRINTF (#1031). sdk/tests/stdio.py configures it, runs both discs with
#               --sci-out and checks the file.
# Version:      0.3.0
# Created:      24-11-2026
# Modified:     28-12-2026 (0.3.0: stdio_out_stopped, #1117), 24-12-2026 (0.2.0: stdio_out_integer, INTEGER_PRINTF, #1031)
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/stdio -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(stdio_out LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

foreach(_te IN ITEMS 1 0)
	if(_te)
		set(_disc stdio_out)
	else()
		set(_disc stdio_out_control)
	endif()
	saturn_add_disc(${_disc}
		SOURCES main.c
		IP_TITLE "SATURN-FULLSET STDIO"
	)
	target_compile_definitions(${_disc} PRIVATE STDIO_TEST_TE=${_te})
endforeach()

# The same program with picolibc's integer printf (#1031): each number with a point comes out as *float*.
saturn_add_disc(stdio_out_integer
	SOURCES main.c
	INTEGER_PRINTF
	IP_TITLE "SATURN-FULLSET STDIO"
)
target_compile_definitions(stdio_out_integer PRIVATE STDIO_TEST_TE=1)

# An SCI that doesn't free TDR (#1117).
saturn_add_disc(stdio_out_stopped
	SOURCES stopped.c
	IP_TITLE "SATURN-FULLSET STDIO"
)
