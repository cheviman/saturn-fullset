# Name:         CMakeLists.txt
# Description:  vdp2_tvmd_vblank_in_next_wait with the display off (#416): a disc that samples TVSTAT's VBLANK and the V
#               counter and counts fields by the FRT with the display on and off, for the native and for a console's
#               screen, and its control, the same program with the wait as it was before #416. sdk/tests/field_wait.py
#               configures it, builds both and runs them.
# Version:      0.1.0
# Created:      03-12-2026
# Modified:     03-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/field_wait -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(field_wait LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(field_wait
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET FIELD WAIT"
)

# The control: FIELD_WAIT_CONTROL has the program wait as Janus did before #416, which counts no field with the
# display off.
saturn_add_disc(field_wait_control
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET FIELD WAIT CONTROL"
)
target_compile_definitions(field_wait_control PRIVATE FIELD_WAIT_CONTROL)
