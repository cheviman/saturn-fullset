# Name:         CMakeLists.txt
# Description:  SGL's Cinepak movies on libsgl (#936): the discs sdk/tests/sgl_cpk.py runs, listed by it in SGL_CPK_DISCS
#               as <disc>=<part>=<control>: the part of the record main.c plays, 1 to 6, and what it leaves out, or "none"
# Version:      0.1.0
# Created:      24-12-2026
# Modified:     24-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory. SGL_CPK_FILES
# is the folder where sgl_cpk.py makes the movies of spec/sgl/records/cpk.txt with ffmpeg.

cmake_minimum_required(VERSION 3.21)
project(sgl_cpk LANGUAGES C ASM)

foreach(_needed IN ITEMS SATURN_SDK SGL_CPK_DISCS SGL_CPK_FILES)
	if(NOT ${_needed})
		message(FATAL_ERROR "${_needed} is not set: sdk/tests/sgl_cpk.py configures this project")
	endif()
endforeach()
add_subdirectory("${SATURN_SDK}" sdk)

file(GLOB _movies CONFIGURE_DEPENDS "${SGL_CPK_FILES}/*.CPK")

foreach(_item IN LISTS SGL_CPK_DISCS)
	string(REPLACE "=" ";" _item "${_item}")
	list(POP_FRONT _item _disc _part _control)
	saturn_add_disc(${_disc}
		SOURCES main.c
		LIBRARIES sgl
		FILES ${_movies}
		IP_TITLE "SATURN-FULLSET SGL CPK"
	)
	saturn_add_sound_driver(${_disc})
	target_compile_options(${_disc} PRIVATE -Werror)
	target_compile_definitions(${_disc} PRIVATE SGL_CPK_PART=${_part} CONTROL_${_control})
endforeach()
