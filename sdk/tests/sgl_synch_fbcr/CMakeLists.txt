# Name:         CMakeLists.txt
# Description:  libsgl's FBCR at each V-blank-out (#1206): the discs sdk/tests/sgl_synch_fbcr.py runs, listed by it in
#               SGL_FBCR_DISCS
# Version:      0.1.0
# Created:      29-12-2026
# Modified:     29-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory. An item of
# SGL_FBCR_DISCS is "name|control|DEFINE=value|DEFINE=value...". The controls link a copy of one of the library's files
# with one thing changed, made at configure time as sgl_synch's are (a file without the text stops the configure):
#   zero    libsgl's system.c as before #1206: FBCR 0000 at every V-blank-out, whatever the frame
#   hang    vdp_frame.c without the change that restarts a drawing left in the 1-cycle mode: a wait for ever

cmake_minimum_required(VERSION 3.21)
project(sgl_synch_fbcr LANGUAGES C ASM)

foreach(_needed IN ITEMS SATURN_SDK SGL_FBCR_DISCS)
	if(NOT ${_needed})
		message(FATAL_ERROR "${_needed} is not set: sdk/tests/sgl_synch_fbcr.py configures this project")
	endif()
endforeach()
add_subdirectory("${SATURN_SDK}" sdk)

set(_libsgl "${SATURN_SDK}/janus/libsgl")
set(_libjanus "${SATURN_SDK}/janus/libjanus")

# _copy(<control> <source> <old> <new> [<old> <new>...]) writes <control>.c: source with each old turned into new.
function(_copy control source)
	file(READ "${source}" _text)
	set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${source}")
	set(_pairs ${ARGN})
	while(_pairs)
		list(POP_FRONT _pairs _old _new)
		# <S> stands for a semicolon, which a list's item can't hold
		string(REPLACE "<S>" ";" _old "${_old}")
		string(REPLACE "<S>" ";" _new "${_new}")
		string(FIND "${_text}" "${_old}" _at)
		if(_at EQUAL -1)
			message(FATAL_ERROR "sgl_synch_fbcr's control ${control}: ${source} has no '${_old}'")
		endif()
		string(REPLACE "${_old}" "${_new}" _text "${_text}")
	endwhile()
	# file(CONFIGURE) and not file(WRITE), which ends the lines with CR LF on Windows (tests/file).
	file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/control_${control}.c" CONTENT "${_text}" @ONLY
		NEWLINE_STYLE UNIX)
endfunction()

_copy(zero "${_libsgl}/system.c"
	"_sgl_frame.change = dynamic ? VDP_FRAME_CHANGE_DRAWN : VDP_FRAME_CHANGE_FIELDS<S>"
	"_sgl_frame.change = VDP_FRAME_CHANGE_FIXED<S> _sgl_frame.fbcr_write = true<S> (void)dynamic<S>"
	"_sgl_frame.change_interlaced = VDP_FRAME_CHANGE_FIELD<S>"
	"_sgl_frame.change_interlaced = VDP_FRAME_CHANGE_FIXED<S>")
_copy(hang "${_libjanus}/scu/bus/b/vdp/vdp_frame.c"
	"if (frame->one_cycle) {"
	"if (false) {")

foreach(_item IN LISTS SGL_FBCR_DISCS)
	string(REPLACE "|" ";" _fields "${_item}")
	list(POP_FRONT _fields _disc _control)
	set(_sources main.c)
	if(NOT _control STREQUAL "none")
		list(APPEND _sources "${CMAKE_CURRENT_BINARY_DIR}/control_${_control}.c")
	endif()
	saturn_add_disc(${_disc}
		SOURCES ${_sources}
		LIBRARIES sgl
		IP_TITLE "SATURN-FULLSET SGL FBCR"
	)
	target_include_directories(${_disc} PRIVATE "${_libsgl}" "${_libjanus}/scu" "${_libjanus}/scu/bus/b/vdp")
	target_compile_definitions(${_disc} PRIVATE ${_fields})
endforeach()
