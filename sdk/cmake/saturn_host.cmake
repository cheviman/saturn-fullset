# Name:         saturn_host.cmake
# Description:  saturn_add_host(): a game's logic built and run on the PC, against gamemath and libgame2d as the Saturn
#               has them (#27). For iterating on the logic: it says nothing of how the console draws, sounds or paces
# Version:      0.1.0
# Created:      21-12-2026
# Modified:     21-12-2026
# Author:       Sebastian Toyos

# In an installed Janus, a project of the PC's own compiler (GCC or clang) asks for the host component:
#
#   cmake_minimum_required(VERSION 3.21)
#   project(mygame_host LANGUAGES C)
#   find_package(Janus REQUIRED COMPONENTS host)
#   saturn_add_host(mygame_host SOURCES main.c play.c LIBRARIES game2d)
#   saturn_add_asset(mygame_host player.png FORMAT sprite4 FRAME 32x24)
#
#   saturn_add_host(<name>
#   	SOURCES <file>...                 # the game's own C sources, as saturn_add_disc takes them
#   	[LIBRARIES game2d])               # libgame2d on the PC; gamemath is always there
#
# With game2d the program is the game itself, its main included: it plays the frames it is asked for with the buttons
# of a text file, and writes a line for each call that draws, plays or loads (sdk/host/README.md). Without it, the
# program is the sources given and gamemath, with a main of its own: a test of a game's arithmetic.
# Anything else of Janus (VDP1, VDP2, libmic3d) has no header here, so the build stops at its #include, and a call to the
# SMPC or the SCSP, whose headers input.h and libgame2d's sound need, stops it at the link: there is no function here
# that does nothing in its place.
#
# Needs, set by whoever includes it (JanusConfig.cmake, or sdk/tests/host):
#   SATURN_HOST_DIR           sdk/host: the PC's side
#   SATURN_HOST_JANUS_DIR     sdk/janus, or what the install copies of it: gamemath, libgame2d and their headers

include_guard(GLOBAL)
include(${CMAKE_CURRENT_LIST_DIR}/saturn_asset.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/saturn_text.cmake)

if(NOT CMAKE_C_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$" OR CMAKE_C_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
	message(FATAL_ERROR "saturn_add_host: Janus's headers need GCC or clang, and this is ${CMAKE_C_COMPILER_ID} "
		"(on Windows, MinGW-w64's GCC or LLVM's clang with a MinGW target)")
endif()

# The folders of the headers a game's logic has here, in sdk/janus.
set(_SATURN_HOST_HEADERS libgame2d libjanus/gamemath libjanus/kernel/input libjanus/scu/bus/cpu/smpc
	libjanus/scu/bus/b/scsp libjanus/scu)

# A target's Janus: its headers after the PC's own, so that Janus's malloc.h never hides the PC's, and this folder's
# before both.
function(_saturn_host_flags target)
	set_target_properties(${target} PROPERTIES C_STANDARD 11 C_EXTENSIONS ON)
	target_include_directories(${target} BEFORE PRIVATE "${SATURN_HOST_DIR}/include")
	foreach(_dir IN LISTS _SATURN_HOST_HEADERS)
		target_compile_options(${target} PRIVATE "SHELL:-idirafter \"${SATURN_HOST_JANUS_DIR}/${_dir}\"")
	endforeach()
	# glibc's fortified functions are inline by glibc's own __always_inline, which this side's sys/cdefs.h replaces.
	target_compile_options(${target} PRIVATE -U_FORTIFY_SOURCE)
	if(WIN32)
		target_include_directories(${target} PRIVATE "${SATURN_HOST_DIR}/include-windows")
	endif()
endfunction()

function(_saturn_host_libraries)
	if(TARGET janus_host_gamemath)
		return()
	endif()
	set(_math "${SATURN_HOST_JANUS_DIR}/libjanus/gamemath")
	set(_game2d "${SATURN_HOST_JANUS_DIR}/libgame2d")
	# gamemath's own sources, all of them but the C++ operators.
	file(GLOB _math_sources CONFIGURE_DEPENDS "${_math}/*.c" "${_math}/fix16/*.c" "${_math}/color/*.c")
	if(NOT _math_sources)
		message(FATAL_ERROR "saturn_add_host: no gamemath sources in ${_math}")
	endif()
	add_library(janus_host_gamemath STATIC EXCLUDE_FROM_ALL ${_math_sources} "${SATURN_HOST_DIR}/gamemath_host.c")
	_saturn_host_flags(janus_host_gamemath)
	# The asserts stay in a Release build, as an SDK's libraries keep theirs on the Saturn (libjanus.cmake, #103).
	target_compile_options(janus_host_gamemath PRIVATE -UNDEBUG)
	if(UNIX)
		target_link_libraries(janus_host_gamemath PUBLIC m)
	endif()

	# libgame2d's sources that touch no chip, as they are; the rest is sdk/host's.
	set(_game2d_sources "")
	foreach(_file IN ITEMS actions.c animation.c buttons.c collision.c music.c scene.c sound.c)
		list(APPEND _game2d_sources "${_game2d}/${_file}")
	endforeach()
	set_source_files_properties(${_game2d_sources} PROPERTIES
		COMPILE_OPTIONS "-include;${SATURN_HOST_DIR}/host-internal.h")
	add_library(janus_host_game2d STATIC EXCLUDE_FROM_ALL ${_game2d_sources}
		"${SATURN_HOST_DIR}/game2d_host.c" "${SATURN_HOST_DIR}/game2d_draw.c"
		"${SATURN_HOST_DIR}/game2d_maps.c" "${SATURN_HOST_DIR}/game2d_sound.c")
	_saturn_host_flags(janus_host_game2d)
	target_compile_options(janus_host_game2d PRIVATE -UNDEBUG)
	target_link_libraries(janus_host_game2d PUBLIC janus_host_gamemath)
endfunction()

function(saturn_add_host name)
	cmake_parse_arguments(PARSE_ARGV 1 arg "" "" "SOURCES;LIBRARIES")
	if(arg_UNPARSED_ARGUMENTS)
		message(FATAL_ERROR "saturn_add_host(${name}): unknown arguments: ${arg_UNPARSED_ARGUMENTS}")
	endif()
	if(NOT arg_SOURCES)
		message(FATAL_ERROR "saturn_add_host(${name}): SOURCES is required")
	endif()
	foreach(_library IN LISTS arg_LIBRARIES)
		if(NOT _library STREQUAL "game2d")
			message(FATAL_ERROR "saturn_add_host(${name}): LIBRARIES ${_library}: only game2d is built for the PC")
		endif()
	endforeach()
	_saturn_host_libraries()
	add_executable(${name} ${arg_SOURCES})
	_saturn_host_flags(${name})
	# saturn_add_asset reads it.
	set_target_properties(${name} PROPERTIES SATURN_HOST_PROGRAM TRUE)
	if(arg_LIBRARIES)
		# The PC's main is sdk/host's, which reads the options and calls the game's.
		target_compile_definitions(${name} PRIVATE main=saturn_main)
		target_link_libraries(${name} PRIVATE janus_host_game2d)
	else()
		target_link_libraries(${name} PRIVATE janus_host_gamemath)
	endif()
endfunction()
