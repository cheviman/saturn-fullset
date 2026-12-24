# Name:         saturn_text.cmake
# Description:  saturn_string_characters(): the characters a game's strings use, as a font's characters file the build
#               writes (#696), so the font holds only what the text needs.
# Version:      0.1.0
# Created:      24-12-2026
# Modified:     24-12-2026
# Author:       Sebastian Toyos

# saturn_string_characters(<variable> <language.po>...
#     [WITH <characters.txt>]   # characters the strings don't have and the program draws too (a score's digits)
#     [ENCODING shift_jis])     # WITH's encoding, UTF-8 without it; a PO file's header says its own
#
# Sets <variable> to a characters file (UTF-8, each character once, ascending) with every character of every string of
# the PO files, in the build's folder, written again when they change. It goes where a characters file does:
#
#   saturn_string_characters(ja_characters ja.po)
#   saturn_add_asset(game kanji.bdf FORMAT font CHARS ${ja_characters} GLYPH 16x16 WIDTHS NAME kanji)
#   saturn_add_asset(game ja.po FORMAT strings CHARS ${ja_characters} NAME game_text)
#
# For a font that is a sheet, whose characters file says what the sheet draws and where, it goes in ONLY.
function(saturn_string_characters variable)
	cmake_parse_arguments(PARSE_ARGV 1 arg "" "WITH;ENCODING" "")
	if(NOT variable MATCHES "^[A-Za-z_][A-Za-z0-9_]*$")
		message(FATAL_ERROR "saturn_string_characters(${variable}): the first argument is the variable it sets")
	endif()
	if(NOT arg_UNPARSED_ARGUMENTS OR arg_KEYWORDS_MISSING_VALUES)
		message(FATAL_ERROR "saturn_string_characters(${variable}): it takes PO files, and WITH <characters.txt> and "
			"ENCODING <name> if wanted")
	endif()
	find_program(SATURN_SATASSET satasset HINTS "${SATURN_HOST_TOOLS}" ENV SATURN_HOST_TOOLS)
	if(NOT SATURN_SATASSET)
		message(FATAL_ERROR "satasset not found: build the host tools first (tools/README.md) and pass "
			"-DSATURN_HOST_TOOLS=<their build folder>")
	endif()
	set(_files "")
	foreach(_po IN LISTS arg_UNPARSED_ARGUMENTS)
		cmake_path(ABSOLUTE_PATH _po BASE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" NORMALIZE)
		list(APPEND _files "${_po}")
	endforeach()
	set(_options "")
	set(_with "")
	if(arg_WITH)
		cmake_path(ABSOLUTE_PATH arg_WITH BASE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" NORMALIZE OUTPUT_VARIABLE _with)
		list(APPEND _options --with "${_with}")
	endif()
	if(arg_ENCODING)
		list(APPEND _options --encoding ${arg_ENCODING})
	endif()
	set(_dir "${CMAKE_CURRENT_BINARY_DIR}/characters")
	set(_out "${_dir}/${variable}.txt")
	add_custom_command(OUTPUT "${_out}"
		COMMAND "${CMAKE_COMMAND}" -E make_directory "${_dir}"
		COMMAND "${SATURN_SATASSET}" characters "${_out}" ${_files} ${_options}
		DEPENDS ${_files} ${_with} "${SATURN_SATASSET}"
		COMMENT "Characters of ${variable}"
		VERBATIM)
	set(${variable} "${_out}" PARENT_SCOPE)
endfunction()
