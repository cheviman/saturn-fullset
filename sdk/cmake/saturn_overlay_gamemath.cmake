# Name:         saturn_overlay_gamemath.cmake
# Description:  The parts of an overlay with libjanus's gamemath of its own (saturn_add_overlay's LIBRARIES gamemath,
#               #1172). Run by saturn_add_overlay's build with cmake -P, one MODE at a time.
# Version:      0.1.0
# Created:      29-12-2026
# Modified:     29-12-2026
# Author:       Sebastian Toyos

# MODE copy: the overlay's archive of gamemath, taken from LIB (libjanus.a) into OUT, without the LTO sections, as the
# libraries' copies are (saturn.cmake); DIR is a folder for its members; NAMES, the file written with the names it
# defines. AR, NM, OBJCOPY and OBJDUMP, the toolchain's.
#
# MODE roots: ROOTS, the file written with what the program must link into the resident code for these overlays, as ld's
# -u options: OBJECTS (their objects, after "--") refer to it, or two of them have their own copy of it. NAMES, their
# gamemath names files, in the same order; NM.
#
# MODE report: what the link did: ELF, the program; OVERLAYS, the overlays' names, NAMES, their names files, and
# OBJECTS, their objects, the three lists with "," between; PROGRAM; NM.
#
# Why gamemath alone: what may be in two places is code with no state of its own. libjanus's other modules have the
# interrupt vectors' handlers, the allocator's heap, the sync's state (#1172): a second copy would be a second state.
# gamemath is arithmetic on its arguments and read-only tables, and MODE copy stops the build if a member of it ever
# has a byte that is written.

cmake_minimum_required(VERSION 3.21)

function(_require)
	foreach(_var IN LISTS ARGN)
		if(NOT DEFINED ${_var} OR "${${_var}}" STREQUAL "")
			message(FATAL_ERROR "saturn_overlay_gamemath.cmake: MODE ${MODE}: ${_var} is not set")
		endif()
	endforeach()
endfunction()

function(_tool out_var)
	execute_process(COMMAND ${ARGN} RESULT_VARIABLE _result OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
	if(NOT _result EQUAL 0)
		string(JOIN " " _command ${ARGN})
		message(FATAL_ERROR "saturn_overlay_gamemath.cmake: ${_command}: ${_result}: ${_err}")
	endif()
	set(${out_var} "${_out}" PARENT_SCOPE)
endfunction()

# The names nm -P prints with one of <types>, from a file or an archive.
function(_names object types out_var)
	_tool(_symbols "${NM}" -P ${ARGN} "${object}")
	string(REGEX MATCHALL "[^\r\n]+ [${types}]( [^\r\n]*)?" _lines "${_symbols}")
	list(TRANSFORM _lines REPLACE " .*$" "")
	set(${out_var} "${_lines}" PARENT_SCOPE)
endfunction()

_require(MODE NM)
if(MODE STREQUAL "copy")
	_require(LIB OUT DIR NAMES AR OBJCOPY OBJDUMP)
	_tool(_members "${AR}" t "${LIB}")
	# libjanus's archive keeps no folders: gamemath's members by their sources' names. A source of gamemath with a name
	# of another kind stays resident until it is added here.
	string(REGEX MATCHALL "[^\r\n]+" _members "${_members}")
	list(FILTER _members INCLUDE REGEX "^(color|fix16[a-z0-9_]*|int16|int32|uint16|uint32|uint64|math3d|math3d_view)\\.(c|cxx)\\.(o|obj)$")
	if(NOT _members)
		message(FATAL_ERROR "saturn_overlay_gamemath.cmake: no gamemath member in ${LIB}")
	endif()
	file(REMOVE_RECURSE "${DIR}")
	file(MAKE_DIRECTORY "${DIR}")
	file(REMOVE "${OUT}")
	execute_process(COMMAND "${AR}" x "${LIB}" ${_members} WORKING_DIRECTORY "${DIR}" RESULT_VARIABLE _result)
	if(NOT _result EQUAL 0)
		message(FATAL_ERROR "saturn_overlay_gamemath.cmake: ${AR} x ${LIB}: ${_result}")
	endif()
	set(_copies "")
	foreach(_member IN LISTS _members)
		set(_copy "${DIR}/${_member}")
		_tool(_out "${OBJCOPY}" "--remove-section=.gnu.lto_*" "--remove-section=.gnu.debuglto_*" "${_copy}")
		# A section in memory that isn't read only is state, unless it is empty.
		_tool(_sections "${OBJDUMP}" -h "${_copy}")
		string(REGEX MATCHALL "[0-9]+ +[^ ]+ +[0-9a-f]+ [^\r\n]*\r?\n[^\r\n]*" _headers "${_sections}")
		foreach(_header IN LISTS _headers)
			if(_header MATCHES "ALLOC" AND NOT _header MATCHES "READONLY" AND NOT _header MATCHES "^[0-9]+ +[^ ]+ +00000000 ")
				message(FATAL_ERROR "saturn_overlay_gamemath.cmake: ${_member} has state, which may not be in two "
					"places: ${_header}")
			endif()
		endforeach()
		list(APPEND _copies "${_copy}")
	endforeach()
	_tool(_out "${AR}" rcs "${OUT}" ${_copies})
	# The strong ones: what a member defines weak (C++'s inline functions) stays as any library's.
	_names("${OUT}" "TRDG" _defined -g --defined-only)
	list(REMOVE_DUPLICATES _defined)
	list(JOIN _defined "\n" _list)
	file(WRITE "${NAMES}" "${_list}\n")
elseif(MODE STREQUAL "roots")
	_require(ROOTS NAMES)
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
	string(REPLACE "," ";" NAMES "${NAMES}")
	set(_roots "")
	set(_copied "")
	foreach(_object _names_file IN ZIP_LISTS _objects NAMES)
		_names("${_object}" "U" _undefined -u)
		list(APPEND _roots ${_undefined})
		# The overlay's own copies: what it defines weak, of its gamemath's names.
		file(STRINGS "${_names_file}" _gamemath)
		_names("${_object}" "WV" _weak -g --defined-only)
		foreach(_name IN LISTS _weak)
			if(_name IN_LIST _gamemath)
				if(_name IN_LIST _copied)
					list(APPEND _roots "${_name}")
				endif()
				list(APPEND _copied "${_name}")
			endif()
		endforeach()
	endforeach()
	list(REMOVE_DUPLICATES _roots)
	list(SORT _roots)
	set(_list "")
	foreach(_name IN LISTS _roots)
		string(APPEND _list "-u ${_name}\n")
	endforeach()
	file(WRITE "${ROOTS}" "${_list}")
elseif(MODE STREQUAL "report")
	_require(ELF OVERLAYS NAMES OBJECTS PROGRAM)
	string(REPLACE "," ";" OVERLAYS "${OVERLAYS}")
	string(REPLACE "," ";" NAMES "${NAMES}")
	string(REPLACE "," ";" OBJECTS "${OBJECTS}")
	_names("${ELF}" "WV" _weak)
	_names("${ELF}" "TRDG" _strong)
	foreach(_ovl _names_file _object IN ZIP_LISTS OVERLAYS NAMES OBJECTS)
		file(STRINGS "${_names_file}" _gamemath)
		# A name weak in the program's link is one overlay's: the one whose object has it (two were made resident).
		_names("${_object}" "WV" _own -g --defined-only)
		set(_moved "")
		set(_resident "")
		foreach(_name IN LISTS _gamemath)
			# A name in neither is one nothing uses, which the link left out.
			if(_name IN_LIST _strong)
				list(APPEND _resident "${_name}")
			elseif(_name IN_LIST _weak AND _name IN_LIST _own)
				list(APPEND _moved "${_name}")
			endif()
		endforeach()
		list(JOIN _moved " " _moved)
		list(JOIN _resident " " _resident)
		# Not message(STATUS): that goes to stdout without the program's name in a build's output.
		message("${PROGRAM}: of libjanus's gamemath, moved into overlay ${_ovl}: ${_moved}\n"
			"${PROGRAM}: of libjanus's gamemath, resident: ${_resident}")
	endforeach()
else()
	message(FATAL_ERROR "saturn_overlay_gamemath.cmake: MODE is '${MODE}': copy, roots or report")
endif()
