# Name:         CMakeLists.txt
# Description:  The streamed sound test's discs (#17): one program built once for each thing it does (AST_DISC,
#               audio_stream_test.h). sdk/tests/audio_stream.py writes the files they play and read, configures this
#               project, runs the discs and checks the record, sound RAM and the sound.
# Version:      0.2.0
# Created:      30-11-2026
# Modified:     29-12-2026 (0.2.0: AST_SHARED, AST_SHARED_LOW and the disc alone, #1224)
#               27-12-2026 (0.1.9: AST_QOA_FEED, #1078)
#               26-12-2026 (0.1.8: AST_DMA, #1070)
#               25-12-2026 (0.1.7: the disc start, #1046)
#               24-12-2026 (0.1.5: AST_SIZED, #1026; 0.1.6: the disc change, #1029)
#               23-12-2026 (0.1.4: AST_DRIVE, #997)
#               22-12-2026 (0.1.3: two sounds, and its controls, #487)
#               05-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/audio_stream -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF
#   	-DAST_FILES=<the folder audio_stream.py wrote: LONG.QOA, VOICE.QOA, VOICE32.QOA, SECOND.QOA, BROKEN.QOA, DATA.BIN and PACK.BIN>
#   	-DAST_DISCS=<the discs to build, of the names below>
#   	[-DAST_DRIVER=<a folder with a driver's sources in the place of sdk/sound: a control's>]
#   	[-DAST_FEED=<a scsp_feed.c in the place of libjanus's: a control's, #408>]
#   	[-DAST_LEVEL=<the play's TL: a control's, #17>]
#   	[-DAST_VOICE_LEFT_OUT=1: a control's, #487, the second sound never played]
#   	[-DAST_CHANGE_PLAYED=1: a control's, #1029, each change a play]
#   	[-DAST_START_LEFT_OUT=1: a control's, #1046, every play from the file's first sample]
#   	[-DAST_EXECUTE=<a cd-block_execute.c in the place of libjanus's: a control's, #951>]
#   	[-DAST_DRIVE=<a drive.c in the place of libcodec's: a control's, #997>]
#   	[-DAST_QOA_FEED=<a qoa_feed.c in the place of libcodec's: a control's, #1078>]
#   	[-DAST_SIZED=1: each sound's buffers sized for what it plays, #1026]
#   	[-DAST_DMA=1: the samples to sound RAM by the SCU's DMA, #1070]
#   	[-DAST_PACED=1: an update takes one sector and a job decodes one update's share, #1122]
#   	[-DAST_SHARED=1: each sound has a buffer and shares the drive with background reads, #1224]
#   	[-DAST_SHARED_LOW=1: a control's, #1224, the sound's reads with no priority over the program's]

cmake_minimum_required(VERSION 3.21)
project(audio_stream LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
if(NOT EXISTS "${AST_FILES}/LONG.QOA" OR NOT AST_DISCS)
	message(FATAL_ERROR "AST_FILES is not the folder audio_stream.py writes, or AST_DISCS names no disc")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

if(AST_FEED)
	# A control's libjanus (#408): scsp_feed.c, the SH-2's side of the feeds, in the place of the SDK's, and nothing else.
	get_target_property(_janus_sources janus SOURCES)
	list(LENGTH _janus_sources _before)
	list(FILTER _janus_sources EXCLUDE REGEX "/scsp_feed\\.c$")
	list(LENGTH _janus_sources _after)
	math(EXPR _after "${_after} + 1")
	if(NOT _before EQUAL _after)
		message(FATAL_ERROR "AST_FEED: libjanus has no scsp_feed.c, or more than one")
	endif()
	set_property(TARGET janus PROPERTY SOURCES ${_janus_sources} "${AST_FEED}")
endif()

if(AST_EXECUTE)
	# A control's libjanus (#951): cd-block_execute.c in the place of the SDK's, and nothing else.
	get_target_property(_janus_sources janus SOURCES)
	list(LENGTH _janus_sources _before)
	list(FILTER _janus_sources EXCLUDE REGEX "/cd-block_execute\\.c$")
	list(LENGTH _janus_sources _after)
	math(EXPR _after "${_after} + 1")
	if(NOT _before EQUAL _after)
		message(FATAL_ERROR "AST_EXECUTE: libjanus has no cd-block_execute.c, or more than one")
	endif()
	set_property(TARGET janus PROPERTY SOURCES ${_janus_sources} "${AST_EXECUTE}")
endif()

if(AST_DRIVE)
	# A control's libcodec (#997): libcodec's drive.c in the place of the SDK's, and nothing else.
	get_target_property(_janus_sources janus_codec SOURCES)
	list(LENGTH _janus_sources _before)
	list(FILTER _janus_sources EXCLUDE REGEX "/libcodec/drive\\.c$")
	list(LENGTH _janus_sources _after)
	math(EXPR _after "${_after} + 1")
	if(NOT _before EQUAL _after)
		message(FATAL_ERROR "AST_DRIVE: libcodec has no drive.c, or more than one")
	endif()
	set_property(TARGET janus_codec PROPERTY SOURCES ${_janus_sources} "${AST_DRIVE}")
endif()

if(AST_QOA_FEED)
	# A control's libcodec (#1078): qoa_feed.c in the place of the SDK's, and nothing else.
	get_target_property(_janus_sources janus_codec SOURCES)
	list(LENGTH _janus_sources _before)
	list(FILTER _janus_sources EXCLUDE REGEX "/libcodec/qoa_feed\\.c$")
	list(LENGTH _janus_sources _after)
	math(EXPR _after "${_after} + 1")
	if(NOT _before EQUAL _after)
		message(FATAL_ERROR "AST_QOA_FEED: libcodec has no qoa_feed.c, or more than one")
	endif()
	set_property(TARGET janus_codec PROPERTY SOURCES ${_janus_sources} "${AST_QOA_FEED}")
endif()

if(AST_DRIVER)
	# The symbols scsp_sound_init() copies the driver from are this target's name and _m68k.
	saturn_add_m68k_program(janus_sound_driver
		SOURCES "${AST_DRIVER}/vectors.sx" "${AST_DRIVER}/driver.c"
		INCLUDE_DIRECTORIES "${AST_DRIVER}" "${SATURN_JANUS_STAGE}/include/janus")
	add_dependencies(janus_sound_driver janus_stage)
endif()

if(AST_SHARED_LOW)
	# A control's libcodec (#1224): the sound's reads below the program's.
	target_compile_definitions(janus_codec PRIVATE CODEC_STREAM_SHARED_PRIORITY=CD_READ_PRIORITY_LOW)
endif()

foreach(_disc IN LISTS AST_DISCS)
	set(_files "${AST_FILES}/LONG.QOA" "${AST_FILES}/VOICE.QOA" "${AST_FILES}/BROKEN.QOA")
	set(_packed "")
	if(_disc STREQUAL "two" OR _disc STREQUAL "cost_two")
		list(APPEND _files "${AST_FILES}/VOICE32.QOA")
	endif()
	if(_disc STREQUAL "change" OR _disc STREQUAL "start")
		list(APPEND _files "${AST_FILES}/SECOND.QOA")
	endif()
	if(AST_SHARED OR _disc STREQUAL "alone")
		list(APPEND _files "${AST_FILES}/DATA.BIN")
	endif()
	if(_disc STREQUAL "reads" OR _disc STREQUAL "two")
		list(APPEND _files "${AST_FILES}/DATA.BIN")
		set(_packed COMPRESSED "${AST_FILES}/PACK.BIN")
	endif()
	list(REMOVE_DUPLICATES _files)
	saturn_add_disc(audio_stream_${_disc}
		SOURCES main.c
		LIBRARIES codec
		FILES ${_files}
		${_packed}
		IP_TITLE "SATURN-FULLSET AUDIO STREAM"
	)
	string(TOUPPER "AST_${_disc}" _name)
	target_compile_definitions(audio_stream_${_disc} PRIVATE AST_DISC=${_name})
	if(DEFINED AST_LEVEL)
		target_compile_definitions(audio_stream_${_disc} PRIVATE AST_LEVEL=${AST_LEVEL})
	endif()
	if(DEFINED AST_DMA)
		target_compile_definitions(audio_stream_${_disc} PRIVATE AST_DMA=${AST_DMA})
	endif()
	if(DEFINED AST_SHARED)
		target_compile_definitions(audio_stream_${_disc} PRIVATE AST_SHARED=${AST_SHARED})
	endif()
	if(DEFINED AST_PACED)
		target_compile_definitions(audio_stream_${_disc} PRIVATE AST_PACED=${AST_PACED})
	endif()
	if(DEFINED AST_SIZED)
		target_compile_definitions(audio_stream_${_disc} PRIVATE AST_SIZED=${AST_SIZED})
	endif()
	if(DEFINED AST_CHANGE_PLAYED)
		target_compile_definitions(audio_stream_${_disc} PRIVATE AST_CHANGE_PLAYED=${AST_CHANGE_PLAYED})
	endif()
	if(DEFINED AST_START_LEFT_OUT)
		target_compile_definitions(audio_stream_${_disc} PRIVATE AST_START_LEFT_OUT=${AST_START_LEFT_OUT})
	endif()
	if(DEFINED AST_VOICE_LEFT_OUT)
		target_compile_definitions(audio_stream_${_disc} PRIVATE AST_VOICE_LEFT_OUT=${AST_VOICE_LEFT_OUT})
	endif()
	if(AST_DRIVER)
		saturn_embed_m68k_program(audio_stream_${_disc} janus_sound_driver)
	else()
		saturn_add_sound_driver(audio_stream_${_disc})
	endif()
endforeach()
