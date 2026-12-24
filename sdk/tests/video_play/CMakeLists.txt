# Name:         CMakeLists.txt
# Description:  The video player test's discs (#400): one program built once for each thing it does (AVT_DISC,
#               video_play_test.h). sdk/tests/video_play.py writes the videos they play, configures this project, runs
#               the discs and checks the screen, the sound and the record.
# Version:      0.4.0
# Created:      22-12-2026
# Modified:     24-12-2026 (0.4.0: film, #1024);
#               24-12-2026 (0.3.0: trips, #1022); 24-12-2026 (0.2.0: another read, a refused stream and PAL, #984);
#               22-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/video_play -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF
#   	-DAVT_FILES=<the folder video_play.py wrote: VIDEO.SVD, LONG.SVD, BROKEN.SVD, CUT.SVD, OTHER.BIN, SONG.QOA
#   	and, for rgb, trips and console, RGB.SVD, TRIPS.SVD and CONSOLE.SVD; for film,
#   	FILM.CPK, MID.BIN and FAR.BIN>
#   	-DAVT_DISCS=<the discs to build, of the names below>

cmake_minimum_required(VERSION 3.21)
project(video_play LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
if(NOT EXISTS "${AVT_FILES}/VIDEO.SVD" OR NOT AVT_DISCS)
	message(FATAL_ERROR "AVT_FILES is not the folder video_play.py writes, or AVT_DISCS names no disc")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

foreach(_disc IN LISTS AVT_DISCS)
	set(_files "${AVT_FILES}/VIDEO.SVD")
	set(_order "")
	if(_disc STREQUAL "late")
		set(_files "${AVT_FILES}/LONG.SVD")
	elseif(_disc STREQUAL "rgb")
		set(_files "${AVT_FILES}/RGB.SVD")
	elseif(_disc STREQUAL "console")
		set(_files "${AVT_FILES}/CONSOLE.SVD")
	elseif(_disc STREQUAL "broken")
		list(APPEND _files "${AVT_FILES}/BROKEN.SVD" "${AVT_FILES}/CUT.SVD")
	elseif(_disc STREQUAL "other")
		set(_files "${AVT_FILES}/LONG.SVD" "${AVT_FILES}/OTHER.BIN")
	elseif(_disc STREQUAL "trips")
		set(_files "${AVT_FILES}/TRIPS.SVD" "${AVT_FILES}/OTHER.BIN")
	elseif(_disc STREQUAL "film")
		# OTHER.BIN next to the movie, and FAR.BIN past MID.BIN.
		set(_order FILM.CPK OTHER.BIN MID.BIN FAR.BIN)
		list(TRANSFORM _order PREPEND "${AVT_FILES}/" OUTPUT_VARIABLE _files)
	elseif(_disc STREQUAL "busy" OR _disc STREQUAL "free")
		list(APPEND _files "${AVT_FILES}/SONG.QOA")
	endif()
	saturn_add_disc(video_play_${_disc}
		SOURCES main.c
		LIBRARIES codec
		FILES ${_files}
		DISC_ORDER ${_order}
		IP_TITLE "SATURN-FULLSET VIDEO PLAY"
	)
	string(TOUPPER "AVT_${_disc}" _name)
	target_compile_definitions(video_play_${_disc} PRIVATE AVT_DISC=${_name})
	saturn_add_sound_driver(video_play_${_disc})
endforeach()
