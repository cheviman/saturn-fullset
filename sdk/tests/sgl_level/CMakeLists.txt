# Name:         CMakeLists.txt
# Description:  The level of the CD's sound through SGL's functions (#935, #1005): sgl_level measures an audio track of
#               known sines, CDDA_TRACK; sgl_level_off is the control, which never starts the analysis.
#               sdk/tests/sgl_level.py writes the track, builds and runs both.
# Version:      0.1.0
# Created:      24-12-2026
# Modified:     24-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(sgl_level LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
if(NOT CDDA_TRACK)
	message(FATAL_ERROR "CDDA_TRACK is not set: the audio track's file (sgl_level.py writes it)")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

foreach(_disc sgl_level sgl_level_off)
	saturn_add_disc(${_disc}
		SOURCES main.c
		LIBRARIES sgl
		AUDIO_TRACKS "${CDDA_TRACK}"
		IP_TITLE "SATURN-FULLSET SGL LEVEL"
	)
	saturn_add_sound_driver(${_disc})
	target_compile_options(${_disc} PRIVATE -Werror)
endforeach()
target_compile_definitions(sgl_level_off PRIVATE CONTROL_START)
