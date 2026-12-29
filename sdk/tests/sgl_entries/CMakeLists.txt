# Name:         CMakeLists.txt
# Description:  Smpc_Peripheral and Smpc_Status slSynch by slSynch, and slRequestCommand's plans, on libsgl (#948): a disc
#               for each item of SGL_ENTRIES_DISCS, which sdk/tests/sgl_entries.py gives with the plan's file
# Version:      0.1.1
# Created:      25-12-2026
# Modified:     29-12-2026 (0.1.1: libjanus/scu for the scu-internal.h of the system.c copied, #1154),
#               25-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
# SGL_ENTRIES_DISCS is a list of disc=plan=interval=control: the plan's file in SGL_ENTRIES_FOLDER, slInitSystem's third
# argument, and none or a control: a text of a libsgl source that file(CONFIGURE) changes in a copy of it.

cmake_minimum_required(VERSION 3.21)
project(sgl_entries LANGUAGES C ASM)

foreach(_needed IN ITEMS SATURN_SDK SGL_ENTRIES_DISCS SGL_ENTRIES_FOLDER)
	if(NOT ${_needed})
		message(FATAL_ERROR "${_needed} is not set: sdk/tests/sgl_entries.py configures this project")
	endif()
endforeach()
add_subdirectory("${SATURN_SDK}" sdk)

set(_libsgl "${SATURN_SDK}/janus/libsgl")
# due: an INTBACK, and new entries, at every V-blank-in and not once a slSynch interval.
set(_due_source system.c)
set(_due_from "	if (_sgl_frame.count > 0) {\n		return false;\n	}\n")
set(_due_to "	/* due */\n")
# push: push and pull as 1 for "yes".
set(_push_source peripheral.c)
set(_push_from "	entry->push = (uint16_t)(data | ~old);\n")
set(_push_to "	entry->push = (uint16_t)(~data & old); /* push */\n")
# mouse: the movement's byte as sign and size, ST-169-R1's reading.
set(_mouse_source peripheral.c)
set(_mouse_from "	return negative ? (byte - MOUSE_SIGN - (over ? MOUSE_OVER : 0)) : (byte + (over ? MOUSE_OVER : 0));\n")
set(_mouse_to "	return negative ? -(int32_t)byte : (int32_t)(byte + (over ? 0 : 0)); /* mouse */\n")
# gun: x in dots, not HCNT.
set(_gun_source peripheral.c)
set(_gun_from "	point->x = seen ? gun->hcnt : 0;\n")
set(_gun_to "	point->x = seen ? (gun->hcnt >> 1) : 0; /* gun */\n")
# queue: the commands that wait, one a field and not all.
set(_queue_source smpc.c)
set(_queue_from ".all = true")
set(_queue_to ".all = false")
# every: SMPC_GETSTS for the next INTBACK alone.
set(_every_source smpc.c)
set(_every_from "		smpc_peripheral_intback_status_every_set(command == SMPC_GETSTS);\n")
set(_every_to "		if (command == SMPC_GETSTS) { smpc_peripheral_intback_status_request(); } /* every */\n")

foreach(_item IN LISTS SGL_ENTRIES_DISCS)
	string(REPLACE "=" ";" _item "${_item}")
	list(POP_FRONT _item _disc _plan _interval _control)
	set(_sources main.c)
	if(NOT _control STREQUAL "none")
		set(_source "${_libsgl}/${_${_control}_source}")
		file(READ "${_source}" _text)
		set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_source}")
		string(FIND "${_text}" "${_${_control}_from}" _at)
		if(_at EQUAL -1)
			message(FATAL_ERROR "${_control}: ${_source} has no '${_${_control}_from}' to change")
		endif()
		string(REPLACE "${_${_control}_from}" "${_${_control}_to}" _text "${_text}")
		# file(CONFIGURE) and not file(WRITE), which ends the lines with CR LF on Windows (tests/file).
		file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/${_control}.c" CONTENT "${_text}" @ONLY)
		list(APPEND _sources "${CMAKE_CURRENT_BINARY_DIR}/${_control}.c")
	endif()
	saturn_add_disc(${_disc}
		SOURCES ${_sources}
		LIBRARIES sgl
		IP_TITLE "SATURN-FULLSET SGL ENTRIES"
	)
	target_include_directories(${_disc} PRIVATE "${SGL_ENTRIES_FOLDER}" "${_libsgl}" "${SATURN_SDK}/janus/libjanus/scu")
	if(_control STREQUAL "none")
		target_compile_options(${_disc} PRIVATE -Werror)
	endif()
	target_compile_definitions(${_disc} PRIVATE "TEST_PLAN=\"${_plan}\"" TEST_INTERVAL=${_interval})
endforeach()
