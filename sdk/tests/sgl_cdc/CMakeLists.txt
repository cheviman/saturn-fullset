# Name:         CMakeLists.txt
# Description:  SGL's CDC functions on libsgl (#935): the discs sdk/tests/sgl_cdc.py runs, listed by it in SGL_CDC_DISCS
# Version:      0.2.0
# Created:      24-12-2026
# Modified:     29-12-2026 (0.2.0: the disc of the states, sgl_cdc_states, #1109)
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory. SGL_CDC_TRACKS
# are the two audio tracks sgl_cdc.py writes.

cmake_minimum_required(VERSION 3.21)
project(sgl_cdc LANGUAGES C ASM)

foreach(_needed IN ITEMS SATURN_SDK SGL_CDC_DISCS SGL_CDC_TRACKS)
	if(NOT ${_needed})
		message(FATAL_ERROR "${_needed} is not set: sdk/tests/sgl_cdc.py configures this project")
	endif()
endforeach()
add_subdirectory("${SATURN_SDK}" sdk)

foreach(_item IN LISTS SGL_CDC_DISCS)
	string(REPLACE "=" ";" _item "${_item}")
	list(POP_FRONT _item _disc _control)
	saturn_add_disc(${_disc}
		SOURCES main.c
		LIBRARIES sgl
		AUDIO_TRACKS ${SGL_CDC_TRACKS}
		IP_TITLE "SATURN-FULLSET SGL CDC"
	)
	target_compile_options(${_disc} PRIVATE -Werror)
	target_compile_definitions(${_disc} PRIVATE CONTROL_${_control})
	if(_disc STREQUAL "sgl_cdc_states")
		target_compile_definitions(${_disc} PRIVATE STATES_DISC)
	endif()
endforeach()
