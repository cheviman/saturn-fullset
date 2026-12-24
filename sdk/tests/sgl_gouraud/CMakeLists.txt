# Name:         CMakeLists.txt
# Description:  slPutPolygonX's Gouraud shading on libsgl (#933): the discs sdk/tests/sgl_gouraud.py runs, listed by it in
#               SGL_GOURAUD_DISCS as <disc>=<control>: the function main.c leaves out, or "none"
# Version:      0.1.0
# Created:      24-12-2026
# Modified:     24-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
# SGL_GOURAUD_CASES is the folder where sgl_gouraud.py writes gouraud_cases.h, the calls of
# spec/sgl/records/gouraud.txt and of print.md's slDec2Hex.

cmake_minimum_required(VERSION 3.21)
project(sgl_gouraud LANGUAGES C ASM)

foreach(_needed IN ITEMS SATURN_SDK SGL_GOURAUD_DISCS SGL_GOURAUD_CASES)
	if(NOT ${_needed})
		message(FATAL_ERROR "${_needed} is not set: sdk/tests/sgl_gouraud.py configures this project")
	endif()
endforeach()
add_subdirectory("${SATURN_SDK}" sdk)

foreach(_item IN LISTS SGL_GOURAUD_DISCS)
	string(REPLACE "=" ";" _item "${_item}")
	list(POP_FRONT _item _disc _control)
	saturn_add_disc(${_disc}
		SOURCES main.c
		LIBRARIES sgl
		IP_TITLE "SATURN-FULLSET SGL GOURAUD"
	)
	target_include_directories(${_disc} PRIVATE "${SGL_GOURAUD_CASES}")
	target_compile_options(${_disc} PRIVATE -Werror)
	target_compile_definitions(${_disc} PRIVATE CONTROL_${_control})
endforeach()
