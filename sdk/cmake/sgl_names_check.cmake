# Name:         sgl_names_check.cmake
# Description:  Fails when a library other than libsgl includes one of the SGL face's headers or defines or calls
#               one of SGL's functions or variables (#484): dependencies go one way, libsgl on our libraries and
#               never the other way round (docs/decisions.md)
# Version:      0.1.0
# Created:      08-12-2026
# Modified:     08-12-2026
# Author:       Sebastian Toyos
#
# Run in script mode after each library is archived (libjanus.cmake), and by sdk/tests/sgl_names.py on its
# controls:
#
#     cmake -DLIBRARY=<name> -DARCHIVE=<lib.a> -DNM=<nm> -DNAMES=<sgl_names.txt> "-DSOURCES=<dir;...>"
#           -P sgl_names_check.cmake
#
# NAMES is libsgl/sgl_names.txt, which gen_interface.py writes from spec/sgl/interface.json: "header <file>" and
# "symbol <name>" lines. The symbols are read from the archive with nm, so what counts is what the library
# defines or calls once compiled, whatever its source spells: a type, a constant or a macro leaves no symbol,
# and a comment that says "SGL's" is no violation. The headers are read from every #include in the source
# folders' C, C++, assembler and header files, by the included file's name with any folder in front of it.
#
# sh-elf's C symbols carry a leading underscore (slSynch is _slSynch in the archive); both spellings count, so
# the check doesn't depend on the target's prefix.

foreach(_var LIBRARY ARCHIVE NM NAMES SOURCES)
	if(NOT DEFINED ${_var} OR "${${_var}}" STREQUAL "")
		message(FATAL_ERROR "sgl_names_check: ${_var} is not given")
	endif()
endforeach()

if(NOT EXISTS "${NAMES}")
	message(FATAL_ERROR "sgl_names_check: ${NAMES} is missing: run sdk/janus/libsgl/gen_interface.py")
endif()

file(STRINGS "${NAMES}" _lines REGEX "^(header|symbol) ")
set(_headers "")
set(_symbols "")
foreach(_line IN LISTS _lines)
	if(_line MATCHES "^header (.+)$")
		list(APPEND _headers "${CMAKE_MATCH_1}")
	elseif(_line MATCHES "^symbol (.+)$")
		list(APPEND _symbols "${CMAKE_MATCH_1}")
	endif()
endforeach()
list(LENGTH _symbols _nsymbols)
list(LENGTH _headers _nheaders)
if(_nsymbols EQUAL 0 OR _nheaders EQUAL 0)
	message(FATAL_ERROR "sgl_names_check: ${NAMES} has no names: a list read wrong would pass everything")
endif()

set(_found "")

# The symbols: nm's POSIX format, one "name type ..." line a symbol (and "archive[member]:" lines between).
execute_process(
	COMMAND "${NM}" -P "${ARCHIVE}"
	RESULT_VARIABLE _nm_result
	OUTPUT_VARIABLE _nm_out
	ERROR_VARIABLE _nm_err)
if(NOT _nm_result EQUAL 0)
	message(FATAL_ERROR "sgl_names_check: ${NM} -P ${ARCHIVE} failed (${_nm_result}): ${_nm_err}")
endif()
string(REGEX MATCHALL "(^|\n)[^ \n:]+ [A-Za-z?] " _entries "${_nm_out}")
set(_names "")
foreach(_entry IN LISTS _entries)
	string(STRIP "${_entry}" _entry)
	string(REGEX REPLACE " [A-Za-z?]$" "" _name "${_entry}")
	list(APPEND _names "${_name}")
endforeach()
list(REMOVE_DUPLICATES _names)
list(LENGTH _names _nnames)
if(_nnames EQUAL 0)
	message(FATAL_ERROR "sgl_names_check: nm found no symbol in ${ARCHIVE}: an archive read wrong would pass")
endif()
foreach(_symbol IN LISTS _symbols)
	foreach(_spelling "${_symbol}" "_${_symbol}")
		list(FIND _names "${_spelling}" _at)
		if(NOT _at EQUAL -1)
			list(APPEND _found "symbol ${_symbol} in ${ARCHIVE}")
		endif()
	endforeach()
endforeach()

# The headers: every #include of the library's sources, by the included file's name.
set(_files "")
foreach(_dir IN LISTS SOURCES)
	if(IS_DIRECTORY "${_dir}")
		file(GLOB_RECURSE _dir_files LIST_DIRECTORIES false
			"${_dir}/*.c" "${_dir}/*.h" "${_dir}/*.cpp" "${_dir}/*.cxx" "${_dir}/*.hpp" "${_dir}/*.sx"
			"${_dir}/*.S" "${_dir}/*.inc")
		list(APPEND _files ${_dir_files})
	elseif(EXISTS "${_dir}")
		list(APPEND _files "${_dir}")
	else()
		message(FATAL_ERROR "sgl_names_check: source ${_dir} doesn't exist")
	endif()
endforeach()
foreach(_file IN LISTS _files)
	file(STRINGS "${_file}" _includes REGEX "^[ \t]*#[ \t]*include[ \t]*[<\"][^>\"]+[>\"]")
	foreach(_include IN LISTS _includes)
		string(REGEX REPLACE "^[ \t]*#[ \t]*include[ \t]*[<\"]([^>\"]+)[>\"].*$" "\\1" _path "${_include}")
		get_filename_component(_header "${_path}" NAME)
		list(FIND _headers "${_header}" _at)
		if(NOT _at EQUAL -1)
			list(APPEND _found "#include <${_path}> in ${_file}")
		endif()
	endforeach()
endforeach()

if(_found)
	list(JOIN _found "\n  " _report)
	message(FATAL_ERROR "sgl_names_check: ${LIBRARY} uses the SGL face's names, which only libsgl may "
		"(#484, docs/decisions.md):\n  ${_report}")
endif()
