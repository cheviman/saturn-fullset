# Name:         player_files.cmake
# Description:  The list of a disc's files that come from the player's own (#1099), read by the two builds that use it:
#               the game's, which writes them with the developer's ROM and names them in saturn_add_disc's PLAYER_FILES,
#               and its disc maker's (disc_maker.cmake), which carries the list in the program. One list, so both discs
#               are the same.
# Version:      0.2.0
# Created:      27-12-2026
# Modified:     28-12-2026 (0.2.0: packed files and audio tracks of the player's, PACKED and TRACKS, #1101)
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
#
# Before the options, two words say what the file is (#1101):
#   STAGE1.BIN  packed stage {rom}       # a file of saturn_add_disc's COMPRESSED: packed for fs_load(), as satpack does
#   TITLE.RAW   track music {music}      # one of its AUDIO_TRACKS that is the player's (PLAYER_TRACKS), by that
#                                        # source's file name; what writes it gives 16-bit stereo samples, or a WAV
# The options after them are as in any line, `copy` too.

# A line's first words that say what its file is, and the kind they make (maker.h's maker_kind_t has them too).
set(_player_files_kinds "packed" "track")

# player_files_read(<list> <root> <prefix>): the lines, each as <prefix>_NAME_<i>, <prefix>_KIND_<i> (file, packed or
# track), <prefix>_OPTIONS_<i> (without the kind's word) and <prefix>_FILES_<i> (those of the options that are files of
# the project), and <prefix>_COUNT.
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
		set(kind "file")
		list(GET words 0 first)
		if(first STREQUAL "packed" OR first STREQUAL "track")
			set(kind "${first}")
			list(POP_FRONT words)
			if(words STREQUAL "")
				message(FATAL_ERROR "${list}: '${line}': nothing writes it after '${kind}'")
			endif()
			list(GET words 0 first)
		endif()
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
		set(${prefix}_KIND_${count} "${kind}" PARENT_SCOPE)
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
#	[PACKED <variable>]          # the paths of the `packed` lines' files, for saturn_add_disc's COMPRESSED
#	[TRACKS <paths> <names>]     # the `track` lines': the paths, for its AUDIO_TRACKS, and the names, for PLAYER_TRACKS
#	[WRITER <command>...]        # what writes them: "<the disc maker>;--write", or a program with the same options
#	[FIRST_OPTIONS <options>...] # before each line's, as disc_maker.h's first_options
#	[INPUTS <id>=<path>...])     # the developer's files, each as {<id>} stands for it
#
# The list for a Saturn build: <files> gets the paths of the disc's files that go as they are, for saturn_add_disc's
# FILES, and <names> the names of those and of the packed ones, for its PLAYER_FILES. A list with a `packed` or a `track`
# line needs PACKED or TRACKS. The file of a packed line is written unpacked: the disc's build packs it, as the maker
# does. A line whose inputs are all given is written by the build; one that lacks an input has no
# rule, so without the developer's ROM the kit builds and the disc, asked for, says which file nothing makes.
function(saturn_player_files files_var names_var)
	cmake_parse_arguments(PARSE_ARGV 2 arg "" "LIST;ROOT;OUTPUT;PACKED" "WRITER;FIRST_OPTIONS;INPUTS;TRACKS")
	list(LENGTH arg_TRACKS tracks_variables)
	if(arg_TRACKS AND NOT tracks_variables EQUAL 2)
		message(FATAL_ERROR "saturn_player_files: TRACKS takes two variables, the tracks' paths and their names")
	endif()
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
	set(packed "")
	set(tracks "")
	set(track_names "")
	math(EXPR last "${line_COUNT} - 1")
	foreach(i RANGE ${last})
		set(out "${arg_OUTPUT}/${line_NAME_${i}}")
		if(line_KIND_${i} STREQUAL "track")
			if(NOT arg_TRACKS)
				message(FATAL_ERROR "saturn_player_files: ${list}: ${line_NAME_${i}} is a track: give TRACKS <paths> <names>")
			endif()
			list(APPEND tracks "${out}")
			list(APPEND track_names "${line_NAME_${i}}")
		elseif(line_KIND_${i} STREQUAL "packed")
			if(NOT arg_PACKED)
				message(FATAL_ERROR "saturn_player_files: ${list}: ${line_NAME_${i}} is packed: give PACKED <variable>")
			endif()
			list(APPEND packed "${out}")
			list(APPEND names "${line_NAME_${i}}")
		else()
			list(APPEND files "${out}")
			list(APPEND names "${line_NAME_${i}}")
		endif()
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
	if(arg_PACKED)
		set(${arg_PACKED} "${packed}" PARENT_SCOPE)
	endif()
	if(arg_TRACKS)
		list(GET arg_TRACKS 0 paths_var)
		list(GET arg_TRACKS 1 track_names_var)
		set(${paths_var} "${tracks}" PARENT_SCOPE)
		set(${track_names_var} "${track_names}" PARENT_SCOPE)
	endif()
endfunction()
