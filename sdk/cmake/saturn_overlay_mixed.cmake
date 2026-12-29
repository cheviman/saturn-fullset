# Name:         saturn_overlay_mixed.cmake
# Description:  Makes one object of an overlay whose sources are C or C++ and assembly (#1167): each object without its
#               LTO sections first, then ld -r of them all. Run by saturn_add_overlay's build with cmake -P, on an
#               overlay with both.
# Version:      0.2.0
# Created:      29-12-2026
# Modified:     29-12-2026 (0.2.0: CHECK, what the sources can't define, #1218); 29-12-2026
# Author:       Sebastian Toyos

# In:  OBJECT, the object to write; DIR, a folder for the copies; LD and OBJCOPY, the toolchain's; GROUPS, ld's option
#      for C++ (--force-group-allocation) or nothing; CHECK, saturn.cmake's script of what the sources can't define
#      (#1218); after --, the objects, in the order of the sources.
#
# janus.specs compiles C and C++ with -flto -ffat-lto-objects, and the assembler's objects have no LTO sections. ld -r
# of both stops with "failed to rename output with object-only section" (binutils 2.44, measured). Those sections go
# anyway before the program's link (saturn.cmake), so they go from each object first, in copies: the object library's
# own are left as the compiler wrote them.

foreach(_var IN ITEMS OBJECT DIR LD OBJCOPY CHECK)
	if(NOT DEFINED ${_var} OR "${${_var}}" STREQUAL "")
		message(FATAL_ERROR "saturn_overlay_mixed.cmake: ${_var} is not set")
	endif()
endforeach()

# The arguments after --.
set(_objects "")
set(_after OFF)
math(EXPR _last "${CMAKE_ARGC} - 1")
foreach(_i RANGE ${_last})
	if(_after)
		list(APPEND _objects "${CMAKE_ARGV${_i}}")
	elseif(CMAKE_ARGV${_i} STREQUAL "--")
		set(_after ON)
	endif()
endforeach()
if(NOT _objects)
	message(FATAL_ERROR "saturn_overlay_mixed.cmake: no objects after --")
endif()

function(_tool)
	execute_process(COMMAND ${ARGN} RESULT_VARIABLE _result ERROR_VARIABLE _err)
	if(NOT _result EQUAL 0)
		file(REMOVE "${OBJECT}")
		string(JOIN " " _command ${ARGN})
		# The tool's words as it wrote them: FATAL_ERROR wraps its text, and ld's carries CHECK's messages (#1218).
		message("${_err}")
		message(FATAL_ERROR "saturn_overlay_mixed.cmake: ${_command}: ${_result}")
	endif()
endfunction()

file(REMOVE_RECURSE "${DIR}")
file(MAKE_DIRECTORY "${DIR}")
set(_copies "")
set(_count 0)
foreach(_object IN LISTS _objects)
	# Numbered: two sources of one name in different folders have objects of one name.
	set(_copy "${DIR}/${_count}.o")
	_tool("${OBJCOPY}" "--remove-section=.gnu.lto_*" "--remove-section=.gnu.debuglto_*" "${_object}" "${_copy}")
	list(APPEND _copies "${_copy}")
	math(EXPR _count "${_count} + 1")
endforeach()
# CHECK after the objects: its DEFINED is true of what comes before it.
_tool("${LD}" -r ${GROUPS} -o "${OBJECT}" ${_copies} "${CHECK}")
