# Name:         CMakeLists.txt
# Description:  The video test's disc (#50): H.264 baseline clips, at lower and lower settings, decoded on the master
#               SH-2 by h264bsd. sdk/tests/video.py writes the clips, configures this project, runs the disc and
#               reads the record.
# Version:      0.1.0
# Created:      30-11-2026
# Modified:     30-11-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/video -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF
#   	-DVIDEO_CLIPS=<the folder video.py wrote: clips.h and CLIPS> -DVIDEO_H264BSD=<h264bsd's checkout>

cmake_minimum_required(VERSION 3.21)
project(video LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
if(NOT IS_DIRECTORY "${VIDEO_CLIPS}" OR NOT IS_DIRECTORY "${VIDEO_H264BSD}/src")
	message(FATAL_ERROR "VIDEO_CLIPS is not the folder video.py writes, or VIDEO_H264BSD is not h264bsd's checkout")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# The counted heap is the codecs test's.
set(_codecs "${CMAKE_CURRENT_SOURCE_DIR}/../codecs")
set(_h264 "")
foreach(_file IN ITEMS byte_stream cavlc conceal deblocking decoder dpb image inter_prediction intra_prediction
		macroblock_layer nal_unit neighbour pic_order_cnt pic_param_set reconstruct sei seq_param_set slice_data
		slice_group_map slice_header storage stream transform util vlc vui)
	list(APPEND _h264 "${VIDEO_H264BSD}/src/h264bsd_${_file}.c")
endforeach()
# A third party's code as it is, with its warnings off and its heap counted (tests/codecs/decoders.cmake).
set_property(SOURCE ${_h264} APPEND PROPERTY COMPILE_OPTIONS -w -include "${_codecs}/alloc.h" -DCODECS_ALLOC_TAKE)

saturn_add_disc(video
	SOURCES main.c "${_codecs}/alloc.c" ${_h264}
	FOLDERS "${VIDEO_CLIPS}/CLIPS"
	IP_TITLE "SATURN-FULLSET VIDEO"
)
target_include_directories(video PRIVATE "${VIDEO_CLIPS}" "${_codecs}" "${VIDEO_H264BSD}/src")
