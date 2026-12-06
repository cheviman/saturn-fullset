# Name:         CMakeLists.txt
# Description:  The test of a sequence (#107): one SH-2 program built into five discs, SONG_TEST 1 to 5 (the song
#               played as written, its tempo changed while it plays, a track turned off and on again, the
#               control that loads it and never plays it, and the song as written while a stereo feed plays, #17),
#               each with Janus's 68000 sound driver and the song
#               satasset converts from song.mid and song.sf2 (make_song.py writes them). sdk/tests/song.py configures
#               it and runs them.
# Version:      0.1.2
# Created:      25-11-2026
# Modified:     05-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as sdk/tests/sound_stream is: the driver needs the 68000's toolchain, which the SDK's own
# build doesn't.
#   cmake -S sdk/tests/song -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(song_test LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# SONG_TEST and its disc, in song.py's order.
set(_tests 1 song_play 2 song_tempo 3 song_tracks 4 song_control 5 song_feed)
while(_tests)
	list(POP_FRONT _tests _test _disc)
	saturn_add_disc(${_disc}
		SOURCES main.c
		IP_TITLE "SATURN-FULLSET SONG"
	)
	target_compile_definitions(${_disc} PRIVATE SONG_TEST=${_test})
	saturn_add_sound_driver(${_disc})
	saturn_add_asset(${_disc} song.mid FORMAT song NAME song SOUNDFONT song.sf2)
endwhile()
