# Name:         CMakeLists.txt
# Description:  The test of sounds with a place (scsp/place.h, #1242): sound_place, and its control, whose listener has its
#               forward axis for the right one. sdk/tests/sound_place.py builds, runs and listens to both.
# Version:      0.1.0
# Created:      30-12-2026
# Modified:     30-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.

cmake_minimum_required(VERSION 3.21)
project(sound_place LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: sdk/tests/sound_place.py configures this project")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

foreach(_disc IN ITEMS sound_place sound_place_swapped)
	saturn_add_disc(${_disc}
		SOURCES main.c
		IP_TITLE "SATURN-FULLSET SOUND PLACE"
	)
	saturn_add_sound_driver(${_disc})
	target_compile_options(${_disc} PRIVATE -Werror)
endforeach()
target_compile_definitions(sound_place_swapped PRIVATE SOUND_PLACE_SWAPPED)
