# Name:         CMakeLists.txt
# Description:  A DSP effect through SGL's functions on libsgl (#1019): the discs sdk/tests/sgl_effect.py runs, the test and
#               its control, which never calls SND_ChgEfct
# Version:      0.1.0
# Created:      25-12-2026
# Modified:     25-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.

cmake_minimum_required(VERSION 3.21)
project(sgl_effect LANGUAGES C ASM)

foreach(_needed IN ITEMS SATURN_SDK SGL_EFFECT_CASES)
	if(NOT ${_needed})
		message(FATAL_ERROR "${_needed} is not set: sdk/tests/sgl_effect.py configures this project")
	endif()
endforeach()
add_subdirectory("${SATURN_SDK}" sdk)

foreach(_disc IN ITEMS sgl_effect sgl_effect_control)
	saturn_add_disc(${_disc}
		SOURCES main.c
		LIBRARIES sgl
		IP_TITLE "SATURN-FULLSET SGL EFFECT"
	)
	saturn_add_sound_driver(${_disc})
	target_compile_options(${_disc} PRIVATE -Werror)
	# cases.h, which the script writes from spec/sgl/records/snd_data.txt.
	target_include_directories(${_disc} PRIVATE "${SGL_EFFECT_CASES}")
endforeach()
target_compile_definitions(sgl_effect_control PRIVATE SGL_EFFECT_CONTROL)
