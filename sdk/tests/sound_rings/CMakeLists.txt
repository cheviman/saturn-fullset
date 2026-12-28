# Name:         CMakeLists.txt
# Description:  A long sample on three slots at once (#1130): sound_rings plays it with a ring for each from
#               scsp_sound_sample_ring_take(). sound_rings_one is the control: copies of the sample, so one ring.
#               sound_rings_margin measures the driver's refills with three streams. sdk/tests/sound_rings.py builds
#               and runs them.
# Version:      0.1.0
# Created:      28-12-2026
# Modified:     28-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(sound_rings LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

foreach(_disc sound_rings sound_rings_one sound_rings_margin)
	saturn_add_disc(${_disc}
		SOURCES main.c
		IP_TITLE "SATURN-FULLSET SOUND RINGS"
	)
	saturn_add_sound_driver(${_disc})
	target_compile_options(${_disc} PRIVATE -Werror)
endforeach()
target_compile_definitions(sound_rings_one PRIVATE SOUND_RINGS_ONE)
target_compile_definitions(sound_rings_margin PRIVATE SOUND_RINGS_MARGIN)
