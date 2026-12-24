# Name:         CMakeLists.txt
# Description:  The bounds of codec/cinepak.h and codec/film.h (#936): the discs sdk/tests/codec_bounds.py runs
# Version:      0.1.0
# Created:      24-12-2026
# Modified:     24-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
# CODEC_BOUNDS_FILES is the folder of the movies codec_bounds.py writes. CODEC_BOUNDS_DISCS lists disc=folder: each
# program is built with that folder's cinepak.c and film.c instead of the library's, which is how a control has a check
# less.

cmake_minimum_required(VERSION 3.21)
project(codec_bounds LANGUAGES C ASM)

foreach(_needed IN ITEMS SATURN_SDK CODEC_BOUNDS_DISCS CODEC_BOUNDS_FILES)
	if(NOT ${_needed})
		message(FATAL_ERROR "${_needed} is not set: sdk/tests/codec_bounds.py configures this project")
	endif()
endforeach()
add_subdirectory("${SATURN_SDK}" sdk)

file(GLOB _movies CONFIGURE_DEPENDS "${CODEC_BOUNDS_FILES}/*.CPK")

foreach(_item IN LISTS CODEC_BOUNDS_DISCS)
	string(REPLACE "=" ";" _item "${_item}")
	list(POP_FRONT _item _disc _sources)
	saturn_add_disc(${_disc}
		SOURCES main.c "${_sources}/cinepak.c" "${_sources}/film.c"
		LIBRARIES sgl
		FILES ${_movies}
		IP_TITLE "SATURN-FULLSET CODEC BOUNDS"
	)
	saturn_add_sound_driver(${_disc})
	target_include_directories(${_disc} BEFORE PRIVATE "${_sources}")
	target_compile_options(${_disc} PRIVATE -Werror)
	# Before the output's size was an argument of codec_cinepak_decode().
	file(STRINGS "${_sources}/cinepak.h" _sized REGEX "uint32_t width_max")
	if(NOT _sized)
		target_compile_definitions(${_disc} PRIVATE DECODE_UNSIZED)
	endif()
	# And before its lines were one of codec_film_output_set().
	file(STRINGS "${_sources}/film.h" _sized REGEX "uint32_t lines\\);")
	if(NOT _sized)
		target_compile_definitions(${_disc} PRIVATE FILM_UNSIZED)
	endif()
endforeach()
