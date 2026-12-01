# Name:         CMakeLists.txt
# Description:  The QOA frames disc (#369): walks the files qoa_frames.py writes, the malformed ones among them, with
#               libcodec. sdk/tests/qoa_frames.py writes cases.c and cases.h, configures this project, runs the disc
#               and checks its record.
# Version:      0.1.0
# Created:      30-11-2026
# Modified:     30-11-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/qoa_frames -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF
#   	-DQOAF_CASES=<the folder qoa_frames.py wrote: cases.c and cases.h>
#   	-DQOAF_LIBCODEC=<the folder of libcodec's sources: the SDK's, or the control's copy without the check>

cmake_minimum_required(VERSION 3.21)
project(qoa_frames LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
foreach(_file IN ITEMS "${QOAF_CASES}/cases.c" "${QOAF_LIBCODEC}/qoa.c")
	if(NOT EXISTS "${_file}")
		message(FATAL_ERROR "${_file} is not there: QOAF_CASES and QOAF_LIBCODEC are what qoa_frames.py gives")
	endif()
endforeach()
add_subdirectory("${SATURN_SDK}" sdk)

# libcodec's own sources and not LIBRARIES codec, so the control's copy is built the same way.
saturn_add_disc(qoa_frames
	SOURCES main.c walk.c "${QOAF_CASES}/cases.c" "${QOAF_LIBCODEC}/qoa.c" "${QOAF_LIBCODEC}/qoa_sh2.sx"
	IP_TITLE "SATURN-FULLSET QOA FRAMES"
)
target_include_directories(qoa_frames PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${QOAF_CASES}" "${QOAF_LIBCODEC}")
