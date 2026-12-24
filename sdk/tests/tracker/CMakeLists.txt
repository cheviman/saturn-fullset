# Name:         CMakeLists.txt
# Description:  The test of a tracker's module as a song (#707): one SH-2 program built into three discs, one that plays
#               song.xm, one that plays song.it and loops it, and the control, moved.xm, which is song.xm with one note a
#               row late; each with Janus's 68000 sound driver and the song satasset converts from the module
#               (make_module.py writes them). sdk/tests/tracker.py configures it and runs them.
# Version:      0.1.0
# Created:      24-12-2026
# Modified:     24-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as sdk/tests/song is: the driver needs the 68000's toolchain, which the SDK's own build doesn't.
#   cmake -S sdk/tests/tracker -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(tracker_test LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

function(tracker_disc disc module loop)
	saturn_add_disc(${disc}
		SOURCES main.c
		IP_TITLE "SATURN-FULLSET TRACKER"
	)
	target_compile_definitions(${disc} PRIVATE TRACKER_LOOP=${loop})
	saturn_add_sound_driver(${disc})
	saturn_add_asset(${disc} "${module}" FORMAT song NAME song VOICES 16)
endfunction()

tracker_disc(tracker_xm song.xm false)
tracker_disc(tracker_it song.it true)
tracker_disc(tracker_moved moved.xm false)

# A module whose effect the format doesn't carry, which tracker.py writes: its build must fail, so tracker.py builds the
# discs by their names.
if(TRACKER_REFUSED)
	tracker_disc(tracker_refused "${TRACKER_REFUSED}" false)
endif()
