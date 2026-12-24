# Name:         CMakeLists.txt
# Description:  SGL's sound functions on libsgl (#935): the discs sdk/tests/sgl_sound.py runs, listed by it in
#               SGL_SOUND_DISCS
# Version:      0.1.0
# Created:      24-12-2026
# Modified:     24-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.

cmake_minimum_required(VERSION 3.21)
project(sgl_sound LANGUAGES C ASM)

foreach(_needed IN ITEMS SATURN_SDK SGL_SOUND_DISCS)
	if(NOT ${_needed})
		message(FATAL_ERROR "${_needed} is not set: sdk/tests/sgl_sound.py configures this project")
	endif()
endforeach()
add_subdirectory("${SATURN_SDK}" sdk)

foreach(_item IN LISTS SGL_SOUND_DISCS)
	string(REPLACE "=" ";" _item "${_item}")
	list(POP_FRONT _item _disc _part _control)
	saturn_add_disc(${_disc}
		SOURCES main.c
		LIBRARIES sgl
		IP_TITLE "SATURN-FULLSET SGL SOUND"
	)
	saturn_add_sound_driver(${_disc})
	target_compile_options(${_disc} PRIVATE -Werror)
	target_compile_definitions(${_disc} PRIVATE SGL_SOUND_PART=${_part} CONTROL_${_control})
endforeach()
