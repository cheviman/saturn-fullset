# Name:         player_files.cmake
# Description:  The list of a disc's files that come from the player's own (#1099), read by the two builds that use it:
#               the game's, which writes them with the developer's ROM and names them in saturn_add_disc's PLAYER_FILES,
#               and its disc maker's (disc_maker.cmake), which carries the list in the program. One list, so both discs
#               are the same.
# Version:      0.1.0
# Created:      27-12-2026
# Author:       Sebastian Toyos
#
# From OutRunners Saturn's ports/saturn/rom_files.cmake, whose author gives it here under this repository's MIT licence.
#
# A line of the list is a file's name in the disc's root and then the options of what writes it; the path to write goes
# after them. '#' starts a comment.
#
#   # the ROM as it is, and what the maker's write function makes of it
#   TOWER.ROM   copy {rom}
#   TILES.BIN   tiles {rom}
#   MAP.BIN     map {rom} levels/first.txt
#   MUSIC.BIN   music {music}
#
# {<id>} is the path of an input, one of the game's (disc_maker.h) or of INPUTS here; {work} the maker's work folder. An
# option that is a file of the project (a path with '/', from ROOT) is carried in the maker. A line whose first option is
# `copy` copies the file after it.

# player_files_read(<list> <root> <prefix>): the lines, each as <prefix>_NAME_<i>, <prefix>_OPTIONS_<i> and
# <prefix>_FILES_<i> (those of the options that are files of the project), and <prefix>_COUNT.
function(player_files_read list root prefix)
	set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${list}")
	file(STRINGS "${list}" lines)
	set(count 0)
	set(names "")
	foreach(line IN LISTS lines)
		string(STRIP "${line}" line)
		if(line STREQUAL "" OR line MATCHES "^#")
			continue()
		endif()
		separate_arguments(words UNIX_COMMAND "${line}")
		list(POP_FRONT words name)
		if(name MATCHES "[/\\\\]" OR words STREQUAL "")
			message(FATAL_ERROR "${list}: '${line}' is not a file of the disc's root and the options that write it")
		endif()
		if(name IN_LIST names)
			message(FATAL_ERROR "${list}: ${name} twice")
		endif()
		list(APPEND names "${name}")
		list(GET words 0 first)
		list(LENGTH words length)
		if(first STREQUAL "copy" AND NOT length EQUAL 2)
			message(FATAL_ERROR "${list}: '${line}': copy takes one file")
		endif()
		set(files "")
		foreach(word IN LISTS words)
			if(word MATCHES "/" AND NOT word MATCHES "[{}]" AND EXISTS "${root}/${word}" AND NOT IS_DIRECTORY "${root}/${word}")
				list(APPEND files "${word}")
				set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${root}/${word}")
			endif()
		endforeach()
		set(${prefix}_NAME_${count} "${name}" PARENT_SCOPE)
		set(${prefix}_OPTIONS_${count} "${words}" PARENT_SCOPE)
		set(${prefix}_FILES_${count} "${files}" PARENT_SCOPE)
		math(EXPR count "${count} + 1")
	endforeach()
	if(count EQUAL 0)
		message(FATAL_ERROR "${list}: no file")
	endif()
	set(${prefix}_COUNT ${count} PARENT_SCOPE)
endfunction()

# saturn_player_files(<files> <names>
#	LIST <file> [ROOT <folder>] [OUTPUT <folder>]
#	[WRITER <command>...]        # what writes them: "<the disc maker>;--write", or a program with the same options
#	[FIRST_OPTIONS <options>...] # before each line's, as disc_maker.h's first_options
#	[INPUTS <id>=<path>...])     # the developer's files, each as {<id>} stands for it
#
# The list for a Saturn build: <files> gets the paths of the disc's files, for saturn_add_disc's FILES, and <names> their
# names, for its PLAYER_FILES. A line whose inputs are all given is written by the build; one that lacks an input has no
# rule, so without the developer's ROM the kit builds and the disc, asked for, says which file nothing makes.
function(saturn_player_files files_var names_var)
	cmake_parse_arguments(PARSE_ARGV 2 arg "" "LIST;ROOT;OUTPUT" "WRITER;FIRST_OPTIONS;INPUTS")
	if(arg_UNPARSED_ARGUMENTS OR NOT arg_LIST)
		message(FATAL_ERROR "saturn_player_files: LIST <file> is needed; not known: '${arg_UNPARSED_ARGUMENTS}'")
	endif()
	get_filename_component(list "${arg_LIST}" ABSOLUTE)
	if(NOT arg_ROOT)
		set(arg_ROOT "${CMAKE_CURRENT_SOURCE_DIR}")
	endif()
	if(NOT arg_OUTPUT)
		set(arg_OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/player_files")
	endif()
	file(MAKE_DIRECTORY "${arg_OUTPUT}")
	set(ids "")
	foreach(input IN LISTS arg_INPUTS)
		if(NOT input MATCHES "^([^=]+)=(.+)$")
			message(FATAL_ERROR "saturn_player_files: INPUTS '${input}' is not <id>=<path>")
		endif()
		set(id "${CMAKE_MATCH_1}")
		get_filename_component(input_${id} "${CMAKE_MATCH_2}" ABSOLUTE)
		list(APPEND ids "${id}")
	endforeach()
	player_files_read("${list}" "${arg_ROOT}" line)
	set(files "")
	set(names "")
	math(EXPR last "${line_COUNT} - 1")
	foreach(i RANGE ${last})
		set(out "${arg_OUTPUT}/${line_NAME_${i}}")
		list(APPEND files "${out}")
		list(APPEND names "${line_NAME_${i}}")
		list(GET line_OPTIONS_${i} 0 first)
		set(words ${line_OPTIONS_${i}})
		if(NOT first STREQUAL "copy")
			list(PREPEND words ${arg_FIRST_OPTIONS})
		endif()
		set(options "")
		set(depends "${list}")
		foreach(word IN LISTS words)
			if(word IN_LIST line_FILES_${i})
				set(word "${arg_ROOT}/${word}")
				list(APPEND depends "${word}")
			endif()
			foreach(id IN LISTS ids)
				string(FIND "${word}" "{${id}}" at)
				if(NOT at EQUAL -1)
					string(REPLACE "{${id}}" "${input_${id}}" word "${word}")
					if(NOT IS_DIRECTORY "${input_${id}}")
						list(APPEND depends "${input_${id}}")
					endif()
				endif()
			endforeach()
			list(APPEND options "${word}")
		endforeach()
		if(options MATCHES "{[^}]*}")
			continue()    # (an input that wasn't given)
		endif()
		if(first STREQUAL "copy")
			list(GET options 1 from)
			set(command "${CMAKE_COMMAND}" -E copy "${from}" "${out}")
		elseif(arg_WRITER)
			set(command ${arg_WRITER} ${options} "${out}")
			list(GET arg_WRITER 0 program)
			if(EXISTS "${program}" OR TARGET "${program}")
				list(APPEND depends "${program}")
			endif()
		else()
			continue()
		endif()
		add_custom_command(OUTPUT "${out}" COMMAND ${command} DEPENDS ${depends}
			WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}" COMMENT "The player's files: ${line_NAME_${i}}" VERBATIM)
	endforeach()
	set(${files_var} "${files}" PARENT_SCOPE)
	set(${names_var} "${names}" PARENT_SCOPE)
endfunction()
