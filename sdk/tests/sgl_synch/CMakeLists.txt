# Name:         CMakeLists.txt
# Description:  libsgl's slSynch with a late frame (#550): the discs sdk/tests/sgl_synch.py runs, listed by it in
#               SGL_SYNCH_DISCS
# Version:      0.1.1
# Created:      29-12-2026
# Modified:     29-12-2026 (0.1.1: libjanus/scu for the scu-internal.h of the system.c copied, #1154)
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory. An item of
# SGL_SYNCH_DISCS is "name:SynchConst:V-blank-ins late:line 60:cases:control". The controls link a copy of libsgl's
# system.c with one thing changed, made at configure time as sgl_list's late controls are (a system.c without the text
# stops the configure): "waits", where only a slSynch that waits leaves its list waiting, and "any", where the
# V-blank-out's work sends the list that still waits, whatever SynchCount holds.

cmake_minimum_required(VERSION 3.21)
project(sgl_synch LANGUAGES C ASM)

foreach(_needed IN ITEMS SATURN_SDK SGL_SYNCH_DISCS)
	if(NOT ${_needed})
		message(FATAL_ERROR "${_needed} is not set: sdk/tests/sgl_synch.py configures this project")
	endif()
endforeach()
add_subdirectory("${SATURN_SDK}" sdk)

set(_libsgl "${SATURN_SDK}/janus/libsgl")
set(_system_source "${_libsgl}/system.c")
file(READ "${_system_source}" _system)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_system_source}")
set(_waits_old "_sgl_frame.list_each_wait = true;")
set(_waits_new "_sgl_frame.list_each_wait = false; /* sgl_synch_waits */")
set(_any_old "vdp_frame_out_set(&_sgl_frame, _sgl_frame_out, NULL);")
set(_any_new "vdp_frame_out_set(&_sgl_frame, _sgl_frame_out_any, NULL);")
foreach(_control IN ITEMS waits any)
	string(FIND "${_system}" "${_${_control}_old}" _at)
	if(_at EQUAL -1)
		message(FATAL_ERROR "sgl_synch's control ${_control}: ${_system_source} has no text to change")
	endif()
	string(REPLACE "${_${_control}_old}" "${_${_control}_new}" _changed "${_system}")
	if(_control STREQUAL "any")
		# The V-blank-out's work with the list sent first, before the function that asks for it.
		set(_init "static void\n_sgl_frame_init(")
		string(FIND "${_changed}" "${_init}" _at)
		if(_at EQUAL -1)
			message(FATAL_ERROR "sgl_synch's control any: ${_system_source} has no _sgl_frame_init")
		endif()
		set(_wrapper "static void\n_sgl_frame_out_any(void *work)\n{\n\tif (_sgl_frame.list_due) {\n\t\t_sgl_frame_list(NULL);\n\t\t_sgl_frame.list_due = false;\n\t}\n\t_sgl_frame_out(work);\n}\n\n")
		string(REPLACE "${_init}" "${_wrapper}${_init}" _changed "${_changed}")
	endif()
	# file(CONFIGURE) and not file(WRITE), which ends the lines with CR LF on Windows (tests/file).
	file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/system_${_control}.c" CONTENT "${_changed}" @ONLY
		NEWLINE_STYLE UNIX)
endforeach()

foreach(_item IN LISTS SGL_SYNCH_DISCS)
	string(REPLACE ":" ";" _fields "${_item}")
	list(GET _fields 0 _disc)
	list(GET _fields 1 _synch_const)
	list(GET _fields 2 _late_ins)
	list(GET _fields 3 _late_line)
	list(GET _fields 4 _cases)
	list(GET _fields 5 _control)
	set(_sources main.c)
	if(NOT _control STREQUAL "none")
		list(APPEND _sources "${CMAKE_CURRENT_BINARY_DIR}/system_${_control}.c")
	endif()
	saturn_add_disc(${_disc}
		SOURCES ${_sources}
		LIBRARIES sgl
		IP_TITLE "SATURN-FULLSET SGL SYNCH"
	)
	target_include_directories(${_disc} PRIVATE "${_libsgl}" "${SATURN_SDK}/janus/libjanus/scu")
	target_compile_definitions(${_disc} PRIVATE SYNCH_CONST=${_synch_const} LATE_INS=${_late_ins}
		LATE_LINE=${_late_line} "CASES=${_cases}")
endforeach()
