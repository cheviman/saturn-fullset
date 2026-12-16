# Name:         CMakeLists.txt
# Description:  The test project of the INTBACK after the V-blank-in callbacks (#835): a disc with the option and its
#               two controls. sdk/tests/intback_after.py configures it and reads its discs' --events.
# Version:      0.1.0
# Created:      16-12-2026
# Modified:     16-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/intback_after -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(intback_after LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# The option (main.c's VARIANT 0), then its controls: one that sends outside the window, one without the option
saturn_add_disc(intback_after
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET INTBACK AFTER"
)
target_compile_definitions(intback_after PRIVATE "VARIANT=(0)")

saturn_add_disc(intback_after_sends
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET INTBACK SENDS"
)
target_compile_definitions(intback_after_sends PRIVATE "VARIANT=(1)")

saturn_add_disc(intback_after_off
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET INTBACK OFF"
)
target_compile_definitions(intback_after_off PRIVATE "VARIANT=(2)")
