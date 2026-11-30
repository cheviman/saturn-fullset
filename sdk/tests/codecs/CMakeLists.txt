# Name:         CMakeLists.txt
# Description:  The codecs test's discs (#50): one for each decoder (decoders.cmake), which decodes its clips on the
#               master SH-2, and one that decodes QOA on the SCSP's 68000. sdk/tests/audio_codecs.py writes the clips,
#               configures this project, runs the discs and reads the records.
# Version:      0.1.0
# Created:      30-11-2026
# Modified:     30-11-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/codecs -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF
#   	-DCODECS_CLIPS=<the folder audio_codecs.py wrote: <disc>/clips.h and <disc>/CLIPS for each disc>
#   	-DCODECS_DISCS=<the discs to build> and decoders.cmake's CODECS_TREMOR, CODECS_OGG...

cmake_minimum_required(VERSION 3.21)
project(codecs LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
if(NOT IS_DIRECTORY "${CODECS_CLIPS}" OR NOT CODECS_DISCS)
	message(FATAL_ERROR "CODECS_CLIPS is not the folder audio_codecs.py writes, or CODECS_DISCS names no disc")
endif()
add_subdirectory("${SATURN_SDK}" sdk)
include("${CMAKE_CURRENT_SOURCE_DIR}/decoders.cmake")

foreach(_disc IN LISTS CODECS_DISCS)
	set(_clips "${CODECS_CLIPS}/${_disc}")
	if(_disc STREQUAL "qoa_m68k")
		# The decoder is the 68000's; the disc's own program only reads the file's header with it.
		saturn_add_m68k_program(codecs_m68k
			SOURCES vectors.sx m68k.c dec_qoa.c "${CODECS_DIR}/../../janus/libcodec/qoa.c"
			INCLUDE_DIRECTORIES "${CODECS_DIR}/../../janus/libcodec"
			COMPILE_OPTIONS -fno-tree-loop-distribute-patterns
		)
		saturn_add_disc(codecs_${_disc}
			SOURCES main.c run_m68k.c
			LIBRARIES codec
			FOLDERS "${_clips}/CLIPS"
			IP_TITLE "SATURN-FULLSET CODECS"
		)
		saturn_embed_m68k_program(codecs_${_disc} codecs_m68k)
		target_include_directories(codecs_${_disc} PRIVATE "${CODECS_DIR}/../../janus/libcodec")
	else()
		saturn_add_disc(codecs_${_disc}
			SOURCES main.c run_sh2.c
			FOLDERS "${_clips}/CLIPS"
			IP_TITLE "SATURN-FULLSET CODECS"
		)
		codecs_add_decoder(codecs_${_disc} ${_disc})
		if(_disc STREQUAL "qoa")
			# And the sound the build encodes and links (saturn_add_asset's FORMAT qoa), as Q22M's setting: the
			# clip with no path, whose samples must be Q22M's.
			saturn_add_asset(codecs_${_disc} "${CODECS_CLIPS}/linked.wav" FORMAT qoa RATE 22050 CHANNELS 1)
			target_compile_definitions(codecs_${_disc} PRIVATE CODECS_LINKED)
		endif()
	endif()
	target_include_directories(codecs_${_disc} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${_clips}")
	target_compile_definitions(codecs_${_disc} PRIVATE "CODECS_DECODER=\"${_disc}\"")
endforeach()
