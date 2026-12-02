# Name:         CMakeLists.txt
# Description:  The replay test (#403): one SH-2 program, SOUND_REPLAY_TEST 1 (a stream) and 2 (a feed), each built
#               with four builds of Janus's 68000 sound driver: as programs have it; as it was before #403
#               (SOUND_DRIVER_TEST_CA_UNWAITED); with the model of a CA that keeps the last play's after a key on
#               (SOUND_DRIVER_MODEL_CA_STALE); and both, the control. sdk/tests/sound_replay.py configures it and
#               runs the eight discs.
# Version:      0.1.0
# Created:      02-12-2026
# Modified:     02-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as sdk/tests/sound_stream is: the driver needs the 68000's toolchain, which the SDK's own
# build doesn't.
#   cmake -S sdk/tests/sound_replay -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(sound_replay_test LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# The model's old CA lasts this many of the slot's CA reads after a key on (driver.c): a few passes of the driver's
# loop, far less than the 4,096 samples of the play's first block.
set(_stale_reads 4)

# The driver's builds, in sound_replay.py's order: the disc's suffix and the driver's options, "|" between two
# and "-" for none.
set(_builds
	driver "-"
	unwaited "-DSOUND_DRIVER_TEST_CA_UNWAITED"
	model "-DSOUND_DRIVER_MODEL_CA_STALE=${_stale_reads}"
	control "-DSOUND_DRIVER_MODEL_CA_STALE=${_stale_reads}|-DSOUND_DRIVER_TEST_CA_UNWAITED")

foreach(_test IN ITEMS 1 2)
	if(_test EQUAL 1)
		set(_kind stream)
	else()
		set(_kind feed)
	endif()
	set(_rest ${_builds})
	while(_rest)
		list(POP_FRONT _rest _build _options)
		if(_options STREQUAL "-")
			set(_options "")
		endif()
		string(REPLACE "|" ";" _options "${_options}")
		set(_disc replay_${_kind}_${_build})
		saturn_add_disc(${_disc}
			SOURCES main.c
			IP_TITLE "SATURN-FULLSET REPLAY"
		)
		target_compile_definitions(${_disc} PRIVATE SOUND_REPLAY_TEST=${_test})
		saturn_add_sound_driver(${_disc} COMPILE_OPTIONS ${_options})
	endwhile()
endforeach()
