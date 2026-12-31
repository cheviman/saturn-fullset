# Name:         disc_maker.cmake
# Description:  A game's disc maker (#1099), the program the player runs to finish the game's disc with files of their
#               own, for a project built with the PC's compiler. It is one program on each system, so its sources are
#               compiled into it.
# Version:      0.2.2
# Created:      27-12-2026
# Modified:     31-12-2026 (0.2.2: with MSVC, an installed SDL that is MinGW's isn't taken, #1262);
#               28-12-2026 (0.2.1: SDL's own package, whose SDL3::SDL3 is an alias, #1135);
#               28-12-2026 (0.2.0: packed files and audio tracks of the player's, with satpack's packing, #1101);
#               28-12-2026 (0.1.1: on Windows the maker takes paths outside the ANSI code page, #1094)
# Author:       Sebastian Toyos
#
#   find_package(Janus REQUIRED COMPONENTS disc)
#   disc_maker_add(tower_maker
#   	NAME "Tower Saturn"          # the program's name; <target> when it isn't given
#   	LIST ../player_files.txt     # the disc's files that come from the player's (player_files.cmake)
#   	ROOT ..                      # what the list's paths are relative to; the list's folder
#   	SOURCES maker.c              # disc_maker_game and what writes the files (disc_maker.h)
#   	[VERSION 1.0] [AUTHOR "..."] # what Windows says of the program in its properties
#   	[NO_WINDOW])                 # a console program alone
#
# The window needs SDL 3. In order: the one a project already has (SDL3::SDL3-static or SDL3::SDL3), the source tree
# DISC_MAKER_SDL_SOURCE, with DISC_MAKER_FETCH_SDL the release below, downloaded and checked, or an installed one
# (find_package). With none the program is its console alone, and the configure says so. What is given to players is built
# with one of the first three, whose SDL goes inside the program (and with MSVC the C runtime too).

include_guard(GLOBAL)
include("${CMAKE_CURRENT_LIST_DIR}/player_files.cmake")

set(DISC_MAKER_SDL_SOURCE "" CACHE PATH "SDL 3's source, built into the disc maker")
option(DISC_MAKER_FETCH_SDL "Download SDL 3's source and build it into the disc maker" OFF)

# SDL with only what a window with pictures needs: the rest takes most of its build.
macro(_disc_maker_sdl_options)
	set(SDL_SHARED OFF CACHE BOOL "" FORCE)
	set(SDL_STATIC ON CACHE BOOL "" FORCE)
	set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
	set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
	set(SDL_X11_XTEST OFF CACHE BOOL "" FORCE)
	foreach(_part IN ITEMS AUDIO GPU CAMERA JOYSTICK HAPTIC HIDAPI POWER SENSOR)
		set(SDL_${_part} OFF CACHE BOOL "" FORCE)
	endforeach()
endmacro()

# The SDL target the window links, in <var>; empty when there is none.
function(_disc_maker_sdl var)
	if(NOT TARGET SDL3::SDL3-static AND NOT TARGET SDL3::SDL3)
		if(DISC_MAKER_SDL_SOURCE)
			_disc_maker_sdl_options()
			add_subdirectory("${DISC_MAKER_SDL_SOURCE}" "${CMAKE_BINARY_DIR}/disc_maker_sdl" EXCLUDE_FROM_ALL)
		elseif(DISC_MAKER_FETCH_SDL)
			_disc_maker_sdl_options()
			set(version 3.4.20)
			include(FetchContent)
			FetchContent_Declare(disc_maker_sdl
				URL "https://github.com/libsdl-org/SDL/releases/download/release-${version}/SDL3-${version}.tar.gz"
				URL_HASH SHA256=f3bb06f55bed9557227a700af2ea62e49497ebdf58037732a731a5fb3ef8581f)
			FetchContent_MakeAvailable(disc_maker_sdl)
		else()
			find_package(SDL3 CONFIG QUIET)
			# The package's targets are the project's only when it is asked for. SDL's own package gives SDL3::SDL3 as an
			# alias of one of the other two, and an alias takes no properties.
			foreach(target SDL3::SDL3 SDL3::SDL3-shared SDL3::SDL3-static)
				if(TARGET ${target})
					get_target_property(aliased ${target} ALIASED_TARGET)
					if(NOT aliased)
						set_target_properties(${target} PROPERTIES IMPORTED_GLOBAL TRUE)
					endif()
				endif()
			endforeach()
		endif()
	endif()
	# find_package looks beside each folder of PATH, so with MSYS2's there it finds MinGW's SDL, whose folder of headers
	# is the MinGW C library's too: MSVC doesn't compile them (#1262). MinGW's libraries are the .a ones.
	if(MSVC AND SDL3_DIR AND NOT DISC_MAKER_SDL_SOURCE AND NOT DISC_MAKER_FETCH_SDL)
		cmake_path(GET SDL3_DIR PARENT_PATH lib)
		cmake_path(GET lib PARENT_PATH lib)
		if(EXISTS "${lib}/libSDL3.a" OR EXISTS "${lib}/libSDL3.dll.a")
			message(STATUS "The SDL 3 of ${SDL3_DIR} is MinGW's, and the compiler is MSVC: it isn't used")
			set(${var} "" PARENT_SCOPE)
			return()
		endif()
	endif()
	if(TARGET SDL3::SDL3-static)
		set(${var} SDL3::SDL3-static PARENT_SCOPE)
	elseif(TARGET SDL3::SDL3)
		set(${var} SDL3::SDL3 PARENT_SCOPE)
	else()
		set(${var} "" PARENT_SCOPE)
	endif()
endfunction()

# A file's bytes as a C array's, 16 a line (a compiler takes a line of any length, not every one).
function(_disc_maker_bytes file bytes_var size_var)
	file(READ "${file}" bytes HEX)
	string(LENGTH "${bytes}" size)
	math(EXPR size "${size} / 2")
	string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," bytes "${bytes}")
	string(REGEX REPLACE "(0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,)" "\\1\n\t"
		bytes "${bytes}")
	if(size EQUAL 0)
		set(bytes "0")    # (C has no empty array)
	endif()
	set(${bytes_var} "${bytes}" PARENT_SCOPE)
	set(${size_var} ${size} PARENT_SCOPE)
endfunction()

# The list as the C the maker compiles (maker.h, "the list"), written only when it changes.
function(_disc_maker_list list root out)
	player_files_read("${list}" "${root}" line)
	set(carried "")
	set(options "")
	set(files "")
	math(EXPR last "${line_COUNT} - 1")
	foreach(i RANGE ${last})
		set(entries "")
		set(count 0)
		if(line_KIND_${i} STREQUAL "packed")
			set(kind "MAKER_PACKED_FILE")
		elseif(line_KIND_${i} STREQUAL "track")
			set(kind "MAKER_TRACK_FILE")
		else()
			set(kind "MAKER_FILE")
		endif()
		foreach(word IN LISTS line_OPTIONS_${i})
			set(file -1)
			if(word IN_LIST line_FILES_${i})
				list(FIND carried "${word}" file)
				if(file EQUAL -1)
					list(LENGTH carried file)
					list(APPEND carried "${word}")
				endif()
			endif()
			string(REPLACE "\\" "\\\\" word "${word}")
			string(REPLACE "\"" "\\\"" word "${word}")
			string(APPEND entries " { \"${word}\", ${file} },")
			math(EXPR count "${count} + 1")
		endforeach()
		string(APPEND options "static const maker_option_t options_${i}[] = {${entries} };\n")
		string(APPEND files "\t{ \"${line_NAME_${i}}\", ${count}, options_${i}, ${kind} },\n")
	endforeach()
	set(inputs "")
	set(table "")
	set(n 0)
	foreach(file IN LISTS carried)
		_disc_maker_bytes("${root}/${file}" bytes size)
		string(APPEND inputs "static const unsigned char input_${n}[] = {\n\t${bytes}\n};\n")
		string(APPEND table "\t{ \"${file}\", ${size}, input_${n} },\n")
		math(EXPR n "${n} + 1")
	endforeach()
	_disc_maker_bytes("${CMAKE_CURRENT_FUNCTION_LIST_DIR}/font.bmp" bytes size)
	get_filename_component(list_name "${list}" NAME)
	string(CONCAT text "/* Written by disc_maker.cmake from ${list_name}; not to be edited. */\n\n#include \"maker.h\"\n\n"
		"${options}\nconst maker_list_file_t maker_list_files[] = {\n${files}};\n"
		"const int maker_list_file_count = ${line_COUNT};\n\n"
		"${inputs}const maker_list_input_t maker_list_inputs[] = {\n${table}\t{ NULL, 0, NULL }\n};\n"
		"const int maker_list_input_count = ${n};\n\n"
		"const unsigned char maker_font[] = {\n\t${bytes}\n};\nconst size_t maker_font_size = ${size};\n")
	file(CONFIGURE OUTPUT "${out}" CONTENT "${text}" @ONLY NEWLINE_STYLE UNIX)
endfunction()

function(disc_maker_add target)
	cmake_parse_arguments(PARSE_ARGV 1 arg "NO_WINDOW" "NAME;LIST;ROOT;VERSION;AUTHOR" "SOURCES")
	if(arg_UNPARSED_ARGUMENTS OR NOT arg_LIST OR NOT arg_SOURCES)
		message(FATAL_ERROR "disc_maker_add(${target}): LIST and SOURCES are needed; not known: '${arg_UNPARSED_ARGUMENTS}'")
	endif()
	get_filename_component(list "${arg_LIST}" ABSOLUTE)
	if(arg_ROOT)
		get_filename_component(root "${arg_ROOT}" ABSOLUTE)
	else()
		get_filename_component(root "${list}" DIRECTORY)
	endif()
	set(list_c "${CMAKE_CURRENT_BINARY_DIR}/${target}_list.c")
	_disc_maker_list("${list}" "${root}" "${list_c}")

	set(own "")
	foreach(source IN ITEMS main.c make_disc.c input.c files.c run.c zip.c inflate.c ../disc/satdisc_iso.c)
		list(APPEND own "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/${source}")
	endforeach()
	# The packing of a `packed` file, satpack's own (pack_file.h): in share/janus/pack as installed, or in its places in
	# the repository.
	set(pack "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../pack")
	if(EXISTS "${pack}/lz4hc.c")
		set(pack_third "${pack}/lz4.c" "${pack}/lz4hc.c" "${pack}/bcl_lz4.c")
		set(pack_includes "${pack}")
	else()
		set(bcl "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../../sdk/janus/libbcl")
		set(lz4hc "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../third_party/lz4")
		set(pack_third "${bcl}/lz4/lz4.c" "${lz4hc}/lz4hc.c" "${bcl}/bcl_lz4.c")
		set(pack_includes "${pack}" "${bcl}" "${bcl}/lz4" "${lz4hc}")
	endif()
	# (LZ4's and libbcl's files are built with their own warnings, not a game's -Werror)
	if(MSVC)
		set_source_files_properties(${pack_third} PROPERTIES COMPILE_OPTIONS "/W0")
	else()
		set_source_files_properties(${pack_third} PROPERTIES COMPILE_OPTIONS "-w")
	endif()
	add_executable(${target} ${arg_SOURCES} "${list_c}" ${own} "${pack}/pack_file.c" ${pack_third})
	target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}" "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../disc"
		${pack_includes})
	target_compile_features(${target} PRIVATE c_std_11)
	if(MSVC)
		target_compile_definitions(${target} PRIVATE _CRT_SECURE_NO_WARNINGS)
		target_compile_options(${target} PRIVATE /utf-8)
	endif()
	if(arg_NAME)
		set_target_properties(${target} PROPERTIES OUTPUT_NAME "${arg_NAME}")
	else()
		set(arg_NAME "${target}")
	endif()
	# A player's folder may be named in letters outside their Windows' ANSI code page: with this manifest the program's
	# code page is UTF-8, so argv, fopen and the runs' command lines hold any name (Windows 10 1903 on, #1094).
	if(WIN32)
		set(manifest "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../utf8.manifest")
		if(MSVC)
			target_sources(${target} PRIVATE "${manifest}")
		else()
			# Resource 1 of type 24 (RT_MANIFEST) is the process's manifest.
			file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/${target}_manifest.rc" CONTENT "1 24 \"${manifest}\"\n" @ONLY)
			target_sources(${target} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/${target}_manifest.rc")
		endif()
	endif()
	# (a program with no name, version or author is what an antivirus takes for a trojan: #1036)
	if(WIN32 AND arg_VERSION)
		if(NOT arg_VERSION MATCHES "^[0-9]+([.][0-9]+)?([.][0-9]+)?([.][0-9]+)?$")
			message(FATAL_ERROR "disc_maker_add(${target}): VERSION '${arg_VERSION}' is not one to four numbers with points")
		endif()
		string(REPLACE "." "," RC_NUMBERS "${arg_VERSION}")
		set(RC_NAME "${arg_NAME}")
		set(RC_VERSION "${arg_VERSION}")
		set(RC_AUTHOR "${arg_AUTHOR}")
		configure_file("${CMAKE_CURRENT_FUNCTION_LIST_DIR}/version.rc.in" "${CMAKE_CURRENT_BINARY_DIR}/${target}.rc" @ONLY)
		target_sources(${target} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/${target}.rc")
	endif()

	set(sdl "")
	if(NOT arg_NO_WINDOW)
		_disc_maker_sdl(sdl)
		if(NOT sdl)
			message(STATUS "${target}: no SDL 3 (DISC_MAKER_FETCH_SDL, DISC_MAKER_SDL_SOURCE): it has no window, its console alone")
		endif()
	endif()
	if(sdl)
		target_sources(${target} PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/window.c" "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/letters.c"
			"${CMAKE_CURRENT_FUNCTION_LIST_DIR}/folder_dialog.c")
		target_compile_definitions(${target} PRIVATE DISC_MAKER_WINDOW)
		target_link_libraries(${target} PRIVATE ${sdl})
		if(WIN32)
			target_link_libraries(${target} PRIVATE ole32 shell32 uuid)
			if(sdl STREQUAL "SDL3::SDL3")
				add_custom_command(TARGET ${target} POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different
					$<TARGET_FILE:SDL3::SDL3> $<TARGET_FILE_DIR:${target}>)
			endif()
		endif()
	endif()
endfunction()
