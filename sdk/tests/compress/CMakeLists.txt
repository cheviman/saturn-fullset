# Name:         CMakeLists.txt
# Description:  The compression test's project (#34): one disc that reads each corpus file in every candidate
#               format from the disc, unpacks it to high work RAM, VDP1 VRAM and VDP2 VRAM and times it.
#               sdk/tests/compress.py writes the corpus (with satasset and satpack) and corpus.h, configures this
#               project with COMPRESS_CORPUS, runs the disc and reads the record.
# Version:      0.2.1
# Created:      29-11-2026
# Modified:     30-11-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/compress -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF
#   	-DCOMPRESS_CORPUS=<the folder compress.py wrote: corpus.h and the CORPUS folder>
#   	[-DCOMPRESS_TRACE=ON: the display never goes off and each step is named on the screen before it runs]

cmake_minimum_required(VERSION 3.21)
project(compress LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
if(NOT COMPRESS_CORPUS OR NOT EXISTS "${COMPRESS_CORPUS}/corpus.h" OR NOT IS_DIRECTORY "${COMPRESS_CORPUS}/CORPUS")
	message(FATAL_ERROR "COMPRESS_CORPUS is not the folder compress.py writes (corpus.h and CORPUS/)")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(compress
	SOURCES main.c control_copy.sx
	LIBRARIES bcl
	FOLDERS "${COMPRESS_CORPUS}/CORPUS"
	IP_TITLE "SATURN-FULLSET COMPRESS"
)
# corpus.h includes compress_test.h, which is beside main.c, not beside corpus.h.
target_include_directories(compress PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${COMPRESS_CORPUS}")
# The trace build (main.c): for a console run that stops with nothing on the screen. Its times are not the
# measuring disc's (the display stays on).
option(COMPRESS_TRACE "the display on and each step named on the screen before it runs" OFF)
if(COMPRESS_TRACE)
	target_compile_definitions(compress PRIVATE COMPRESS_TRACE)
endif()
# The SR mask of the memcpy control's windows (compress_test.h: 15, the default). compress.py --old-mask gives 14, the
# control of the wrap control (#850): the overflow handler runs inside a window the wrap falls in.
set(COMPRESS_CTL_MASK "" CACHE STRING "the SR mask of the memcpy control's windows, 15 when empty")
if(COMPRESS_CTL_MASK)
	target_compile_definitions(compress PRIVATE COMPRESS_CTL_MASK=${COMPRESS_CTL_MASK})
endif()
