# Name:         saturn_overlay_libraries.cmake
# Description:  Makes a library linked into an overlay the overlay's own (#1155): the global names its object got from
#               the libraries become local to it. Run by saturn_add_overlay's build with cmake -P, on an overlay with
#               LIBRARIES.
# Version:      0.2.1
# Created:      29-12-2026
# Modified:     30-12-2026 (0.2.1: the policies are set, so if() has IN_LIST on every CMake from 3.21, #1172); 29-12-2026 (0.2.0: WEAK, gamemath in an overlay, #1172); 29-12-2026
# Author:       Sebastian Toyos

# In:  OBJECT, the overlay's one object, from ld -r of OWN and the libraries; OWN, the same ld -r of the overlay's
#      sources alone; OVERLAY and PROGRAM, their names, for the errors; NM and OBJCOPY, the toolchain's; WEAK, for an
#      overlay with gamemath (#1172), the file of the names that become weak and not local: the program's link puts the
#      resident code's definition of each in their place, where the resident code has one.
#
# ld -r takes from each archive the members the overlay's sources need, so OBJECT defines their names beside the
# sources'. The program may have the same library, and so may another overlay: those names would be defined twice, or
# the resident code's calls would go into the region. Every global that OBJECT defines and OWN doesn't is a library's,
# and becomes local: the overlay's own calls stay with its copy, and nothing outside sees it. The sources' names stay
# global, since the resident code calls them. What the object only refers to stays undefined, for the program's link.

# A script run with -P has no policies set, and CMake before 4.0 then doesn't know if()'s IN_LIST (CMP0057).
cmake_minimum_required(VERSION 3.21)

foreach(_var IN ITEMS OBJECT OWN OVERLAY PROGRAM NM OBJCOPY)
	if(NOT DEFINED ${_var} OR "${${_var}}" STREQUAL "")
		message(FATAL_ERROR "saturn_overlay_libraries.cmake: ${_var} is not set")
	endif()
endforeach()

# Stops the build, without the object: one left there would be taken for a good one.
function(_fail)
	string(CONCAT _message ${ARGN})
	file(REMOVE "${OBJECT}")
	message(FATAL_ERROR "saturn_add_overlay(${PROGRAM} ${OVERLAY}): ${_message}")
endfunction()

function(_tool out_var)
	execute_process(COMMAND ${ARGN} RESULT_VARIABLE _result OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
	if(NOT _result EQUAL 0)
		string(JOIN " " _command ${ARGN})
		_fail("${_command}: ${_result}: ${_err}")
	endif()
	set(${out_var} "${_out}" PARENT_SCOPE)
endfunction()

# The global names an object defines.
function(_defined object out_var)
	_tool(_symbols "${NM}" -P -g --defined-only "${object}")
	string(REGEX MATCHALL "[^\r\n]+" _lines "${_symbols}")
	list(TRANSFORM _lines REPLACE " .*$" "")
	set(${out_var} "${_lines}" PARENT_SCOPE)
endfunction()

_defined("${OBJECT}" _all)
_defined("${OWN}" _own)
if(_own)
	list(REMOVE_ITEM _all ${_own})
endif()
if(WEAK)
	file(STRINGS "${WEAK}" _weak)
	set(_copied "")
	foreach(_name IN LISTS _weak)
		if(_name IN_LIST _all)
			list(APPEND _copied "${_name}")
		endif()
	endforeach()
	if(_copied)
		list(REMOVE_ITEM _all ${_copied})
		list(JOIN _copied "\n" _list)
		file(WRITE "${OBJECT}.weak" "${_list}\n")
		_tool(_out "${OBJCOPY}" "--weaken-symbols=${OBJECT}.weak" "${OBJECT}")
	endif()
endif()
if(_all)
	list(JOIN _all "\n" _list)
	file(WRITE "${OBJECT}.libraries" "${_list}\n")
	_tool(_out "${OBJCOPY}" "--localize-symbols=${OBJECT}.libraries" "${OBJECT}")
endif()
