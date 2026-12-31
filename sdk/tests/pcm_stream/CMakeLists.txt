# Name:         CMakeLists.txt
# Description:  The discs of a stream of samples with nothing to decode (#1265): one program built once for each thing it
#               does (main.c's PCM_DISC). sdk/tests/pcm_stream.py writes the files they play and read, configures this
#               project, runs the discs and judges their lines, sound RAM and the sound.
# Version:      0.1.0
# Created:      31-12-2026
# Modified:     31-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/pcm_stream -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF
#   	-DPS_FILES=<the folder pcm_stream.py wrote: A.PCM, A16.PCM, B16.PCM, A.QOA and DATA.BIN>
#   	-DPS_DISCS=<the discs to build: loop, shared, change, cost8, cost16, costq, costqm, wrong_loop>
#   	[-DPS_DRIVER=<a folder with a driver's sources in the place of sdk/sound: a control's>]

cmake_minimum_required(VERSION 3.21)
project(pcm_stream LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
if(NOT EXISTS "${PS_FILES}/A.PCM" OR NOT PS_DISCS)
	message(FATAL_ERROR "PS_FILES is not the folder pcm_stream.py writes, or PS_DISCS names no disc")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

if(PS_DRIVER)
	# The symbols scsp_sound_init() copies the driver from are this target's name and _m68k.
	saturn_add_m68k_program(janus_sound_driver
		SOURCES "${PS_DRIVER}/vectors.sx" "${PS_DRIVER}/driver.c"
		INCLUDE_DIRECTORIES "${PS_DRIVER}" "${SATURN_JANUS_STAGE}/include/janus")
	if(TARGET janus_stage)
		add_dependencies(janus_sound_driver janus_stage)
	endif()
endif()

foreach(_disc IN LISTS PS_DISCS)
	# The control's disc is the loop's, told to expect the loop a sample later.
	set(_kind "${_disc}")
	set(_wrong 0)
	if(_disc STREQUAL "wrong_loop")
		set(_kind loop)
		set(_wrong 1)
	endif()
	string(TOUPPER "PCM_${_kind}" _name)

	saturn_add_disc(pcm_stream_${_disc}
		SOURCES main.c
		LIBRARIES codec
		FILES "${PS_FILES}/A.PCM" "${PS_FILES}/A16.PCM" "${PS_FILES}/B16.PCM" "${PS_FILES}/A.QOA"
			"${PS_FILES}/DATA.BIN"
		IP_TITLE "SATURN-FULLSET PCM STREAM"
	)
	target_compile_definitions(pcm_stream_${_disc} PRIVATE PCM_DISC=${_name} PCM_WRONG_LOOP=${_wrong})
	if(PS_DRIVER)
		saturn_embed_m68k_program(pcm_stream_${_disc} janus_sound_driver)
	else()
		saturn_add_sound_driver(pcm_stream_${_disc})
	endif()
endforeach()
