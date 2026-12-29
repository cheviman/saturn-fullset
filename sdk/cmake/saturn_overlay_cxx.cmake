# Name:         saturn_overlay_cxx.cmake
# Description:  Makes what C++ shares between files an overlay's own (#1058): the weak names of an overlay's object
#               become local to it, and the build stops if one is left, or a COMDAT group. Run by saturn_add_overlay's
#               build with cmake -P, on an overlay with C++ sources.
# Version:      0.2.0
# Created:      26-12-2026
# Modified:     29-12-2026 (0.2.0: KEEP, #1172); 26-12-2026
# Author:       Sebastian Toyos

# In:  OBJECT, the overlay's one object, from ld -r --force-group-allocation; OVERLAY and PROGRAM, their names, for the
#      errors; NM, OBJDUMP and OBJCOPY, the toolchain's; CHECK_ONLY, ON to check OBJECT and change nothing
#      (tests/overlay.py's control); KEEP, for an overlay with gamemath (#1172), the file of the names that stay
#      weak, for the resident code's to take their place in the program's link.
#
# C++ puts an inline function, what a template makes, a class's virtual table with no function to say which file has it,
# an inline variable, and the static variables in any of them, in every file that uses them, each copy a COMDAT group
# under a weak name, and ld keeps one copy of each for the whole program. In a program with overlays that copy could be
# in an overlay, with the resident code's calls and those of the other overlays going there, whatever is in the region.
# So each overlay has its own: ld -r has already kept one copy for all of the overlay's files, as C++ asks, and with
# --force-group-allocation the groups are gone, plain sections in their place. What is left is the names, which here
# become local: nothing outside the overlay sees them, and the overlay's own calls stay with them.
#
# It works on the object, not on the compile (-fno-weak): it doesn't depend on the program's options, the files of one
# overlay share one copy, and inline variables and templates' static members, which -fno-weak leaves as strong names
# defined in every file, link.

foreach(_var IN ITEMS OBJECT OVERLAY PROGRAM NM OBJDUMP OBJCOPY)
	if(NOT DEFINED ${_var} OR "${${_var}}" STREQUAL "")
		message(FATAL_ERROR "saturn_overlay_cxx.cmake: ${_var} is not set")
	endif()
endforeach()

# Stops the build, without the object: one left there would be taken for a good one.
function(_fail)
	string(CONCAT _message ${ARGN})
	if(NOT CHECK_ONLY)
		file(REMOVE "${OBJECT}")
	endif()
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

# The weak names OBJECT defines, one a line: nm's W and V, and u, GNU's unique ones. A weak name it only refers to
# (w, v) is no copy of anything: the program's or a library's, if there is one.
function(_weak_names out_var)
	_tool(_symbols "${NM}" -P -g --defined-only "${OBJECT}")
	string(REGEX MATCHALL "[^\r\n]+ [WVu] [^\r\n]*" _lines "${_symbols}")
	list(TRANSFORM _lines REPLACE " [WVu] .*$" "")
	if(KEEP)
		file(STRINGS "${KEEP}" _keep)
		if(_keep AND _lines)
			list(REMOVE_ITEM _lines ${_keep})
		endif()
	endif()
	set(${out_var} "${_lines}" PARENT_SCOPE)
endfunction()

if(NOT CHECK_ONLY)
	_weak_names(_weak)
	if(_weak)
		list(JOIN _weak "\n" _list)
		file(WRITE "${OBJECT}.local" "${_list}\n")
		_tool(_out "${OBJCOPY}" "--localize-symbols=${OBJECT}.local" "${OBJECT}")
	endif()
endif()

# The check, on what will be linked.
_weak_names(_weak)
if(_weak)
	list(JOIN _weak ", " _list)
	_fail("weak names left in the overlay, whose one copy could be the resident code's: ${_list}")
endif()
_tool(_sections "${OBJDUMP}" -h "${OBJECT}")
if(_sections MATCHES "LINK_ONCE")
	_fail("COMDAT groups left in the overlay, whose one copy could be the resident code's (objdump -h: LINK_ONCE)")
endif()

# A static variable in a function whose type has a destructor registers it with atexit() at its first use: at exit, the
# program would call into the region, whatever it holds by then.
_tool(_undefined "${NM}" -P -u "${OBJECT}")
if(_undefined MATCHES "(^|\n)(_atexit|___cxa_atexit) ")
	_fail("the overlay calls atexit(), which would run its code at the program's exit, when it may not be in the "
		"region: a function's static variable with a destructor does it. Give the type no destructor, or keep the "
		"variable in the resident code")
endif()
