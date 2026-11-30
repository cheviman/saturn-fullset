# Name:         CMakeLists.txt
# Description:  The sound driver's test (#106): one SH-2 program built into five discs, SOUND_TEST 1 to 5 (a
#               16-bit sample, an 8-bit one, both mixed, and two controls), each with Janus's 68000 sound
#               driver embedded by saturn_add_sound_driver. sdk/tests/sound_pcm.py configures it and runs them.
# Version:      0.1.1
# Created:      23-11-2026
# Modified:     29-11-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as sdk/tests/m68k is: the driver needs the 68000's toolchain, which the SDK's own
# build doesn't.
#   cmake -S sdk/tests/sound -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(sound_test LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# SOUND_TEST and its disc, in sound_pcm.py's order.
set(_tests 1 sound_pcm16 2 sound_pcm8 3 sound_mix 4 sound_silent 5 sound_stopped)
while(_tests)
	list(POP_FRONT _tests _test _disc)
	saturn_add_disc(${_disc}
		SOURCES main.c
		IP_TITLE "SATURN-FULLSET SOUND"
	)
	target_compile_definitions(${_disc} PRIVATE SOUND_TEST=${_test})
	saturn_add_sound_driver(${_disc})
endwhile()
