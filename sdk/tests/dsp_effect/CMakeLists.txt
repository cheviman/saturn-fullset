# Name:         CMakeLists.txt
# Description:  The test of a DSP program of the program's own (scsp/dsp.h, #1019): the disc, and its control, which loads
#               none. sdk/tests/dsp_effect.py configures it, runs both and listens to them.
# Version:      0.1.0
# Created:      25-12-2026
# Modified:     25-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.

cmake_minimum_required(VERSION 3.21)
project(dsp_effect LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: sdk/tests/dsp_effect.py configures this project")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

foreach(_disc IN ITEMS dsp_effect dsp_effect_control)
	saturn_add_disc(${_disc}
		SOURCES main.c
		IP_TITLE "SATURN-FULLSET DSP EFFECT"
	)
	saturn_add_sound_driver(${_disc})
	target_compile_options(${_disc} PRIVATE -Werror)
endforeach()
target_compile_definitions(dsp_effect_control PRIVATE DSP_EFFECT_CONTROL)
