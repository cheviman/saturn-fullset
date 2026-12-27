# Name:         CMakeLists.txt
# Description:  The CD-DA test (#108): one SH-2 program built into ten discs, CDDA_TEST 1 to 10 (a track
#               played, played twice with its level changed, paused and stopped, a data read while it
#               plays, two controls, and a pause in a third pass, #236, the
#               track taken up where a read left it, its control and its late repeat, #1092), each with a data track and one audio track, CDDA_TRACK, and
#               Janus's 68000 sound driver embedded by saturn_add_sound_driver. sdk/tests/cdda.py writes
#               the track, configures it and runs them.
# Version:      0.3.0
# Created:      23-11-2026
# Modified:     27-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as sdk/tests/sound is: the driver needs the 68000's toolchain, which the SDK's own
# build doesn't.
#   cmake -S sdk/tests/cdda -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build>
#   	-DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF -DCDDA_TRACK=<file>

cmake_minimum_required(VERSION 3.21)
project(cdda_test LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
if(NOT CDDA_TRACK)
	message(FATAL_ERROR "CDDA_TRACK is not set: the audio track's file (cdda.py writes it)")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# CDDA_TEST and its disc, in cdda.py's order.
set(_tests 1 cdda_play 2 cdda_repeat 3 cdda_pause 4 cdda_read 5 cdda_silent 6 cdda_idle 7 cdda_status
	8 cdda_place 9 cdda_restart 10 cdda_place_late)
while(_tests)
	list(POP_FRONT _tests _test _disc)
	saturn_add_disc(${_disc}
		SOURCES main.c
		AUDIO_TRACKS "${CDDA_TRACK}"
		IP_TITLE "SATURN-FULLSET CDDA"
	)
	target_compile_definitions(${_disc} PRIVATE CDDA_TEST=${_test})
	saturn_add_sound_driver(${_disc})
endwhile()
