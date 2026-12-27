# Name:         CMakeLists.txt
# Description:  The disc of the test of a feed's samples by the SCU's DMA (#1070). sdk/tests/feed_dma.py configures this
#               project, runs the disc and checks what it leaves.
# Version:      0.1.0
# Created:      26-12-2026
# Modified:     26-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as sdk/tests/sound_replay is: the driver needs the 68000's toolchain, which the SDK's own build
# doesn't.
#   cmake -S sdk/tests/feed_dma -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF
#   	[-DFEED_DMA_FEED=<a scsp_feed.c in the place of libjanus's: a control's>]

cmake_minimum_required(VERSION 3.21)
project(feed_dma_test LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

if(FEED_DMA_FEED)
	get_target_property(_janus_sources janus SOURCES)
	list(LENGTH _janus_sources _before)
	list(FILTER _janus_sources EXCLUDE REGEX "/scsp_feed\\.c$")
	list(LENGTH _janus_sources _after)
	math(EXPR _after "${_after} + 1")
	if(NOT _before EQUAL _after)
		message(FATAL_ERROR "FEED_DMA_FEED: libjanus has no scsp_feed.c, or more than one")
	endif()
	set_property(TARGET janus PROPERTY SOURCES ${_janus_sources} "${FEED_DMA_FEED}")
endif()

saturn_add_disc(feed_dma
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET FEED DMA"
	LOW_WORK_RAM
)
saturn_add_sound_driver(feed_dma)
