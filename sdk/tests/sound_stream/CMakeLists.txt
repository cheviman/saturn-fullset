# Name:         CMakeLists.txt
# Description:  The test of a sample longer than a slot reaches (#175): one SH-2 program built into four discs,
#               SOUND_STREAM_TEST 1 to 4 (a 16-bit sample in one pass, an 8-bit one looped, both at once, and the
#               control that plays the first part only), each with Janus's 68000 sound driver embedded by
#               saturn_add_sound_driver. sdk/tests/sound_stream.py configures it and runs them.
# Version:      0.2.0
# Created:      23-11-2026
# Modified:     30-11-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as sdk/tests/sound is: the driver needs the 68000's toolchain, which the SDK's own
# build doesn't.
#   cmake -S sdk/tests/sound_stream -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(sound_stream_test LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# SOUND_STREAM_TEST and its disc, in sound_stream.py's order.
set(_tests 1 stream_s16 2 stream_s8_loop 3 stream_both 4 stream_first_part 5 stream_held)
while(_tests)
	list(POP_FRONT _tests _test _disc)
	saturn_add_disc(${_disc}
		SOURCES main.c
		IP_TITLE "SATURN-FULLSET STREAM"
	)
	target_compile_definitions(${_disc} PRIVATE SOUND_STREAM_TEST=${_test})
	saturn_add_sound_driver(${_disc})
endwhile()
