# Name:         CMakeLists.txt
# Description:  The field length's project (#197): an SH-2 program that sums the FRT over 600 VBLANK-INs and prints
#               the cycles a field takes, for a console's screen: field_length in 320 mode, field_length_352 in 352.
# Version:      0.3.1
# Created:      26-11-2026
# Modified:     30-11-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/field_length -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(field_length LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(field_length
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET FIELD LENGTH"
)

# The same program in 352 mode: the clock the BIOS's clock change routine sets (main.c).
saturn_add_disc(field_length_352
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET FIELD LENGTH 352"
)
target_compile_definitions(field_length_352 PRIVATE FIELD_LENGTH_352)

# FIELD_LENGTH_PAD=N adds N NOPs of code the measurement doesn't run (main.c), to see that the sums don't move with
# where the code sits (#241); 0 or unset, none.
set(FIELD_LENGTH_PAD 0 CACHE STRING "NOPs of code the measurement doesn't run (#241)")
if(FIELD_LENGTH_PAD GREATER 0)
	target_compile_definitions(field_length PRIVATE FIELD_LENGTH_PAD=${FIELD_LENGTH_PAD})
	target_compile_definitions(field_length_352 PRIVATE FIELD_LENGTH_PAD=${FIELD_LENGTH_PAD})
endif()
