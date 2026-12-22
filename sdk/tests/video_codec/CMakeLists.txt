# Name:         CMakeLists.txt
# Description:  The video codec test's disc (#50): videos satvideo made, decoded by libcodec on one SH-2 and on both,
#               and copied to the VDP2. sdk/tests/video_codec.py writes the videos and clips.h, configures this
#               project, runs the disc and checks its record.
# Version:      0.1.0
# Created:      22-12-2026
# Modified:     22-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/video_codec -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF
#   	-DVIDEO_CODEC_CLIPS=<the folder video_codec.py wrote: clips.h and CLIPS>

cmake_minimum_required(VERSION 3.21)
project(video_codec LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
if(NOT EXISTS "${VIDEO_CODEC_CLIPS}/clips.h")
	message(FATAL_ERROR "VIDEO_CODEC_CLIPS is not the folder video_codec.py writes")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(video_codec
	SOURCES main.c
	LIBRARIES codec
	FOLDERS "${VIDEO_CODEC_CLIPS}/CLIPS"
	IP_TITLE "SATURN-FULLSET VIDEO CODEC"
)
target_include_directories(video_codec PRIVATE "${VIDEO_CODEC_CLIPS}" "${CMAKE_CURRENT_SOURCE_DIR}")
