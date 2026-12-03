# Name:         CMakeLists.txt
# Description:  The test project of the VDP1 render callback's count (#79), with a callback longer than the V blank
#               and a list synced inside it (#437). sdk/tests/vdp1_callback.py configures it and reads what its discs
#               write to the debug port.
# Version:      0.2.0
# Created:      03-12-2026
# Modified:     03-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/vdp1_callback -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(vdp1_callback LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# A disc for each mode, so that a mode the library leaves stuck doesn't keep the others from being counted:
# automatic (0), variable with no cap (-1), capped at one frame in 2 and in 3 fields (-2, -3), fixed 1 and 2
foreach(mode IN ITEMS auto:0 m1:-1 m2:-2 m3:-3 f1:1 f2:2)
	string(REPLACE ":" ";" parts "${mode}")
	list(GET parts 0 tag)
	list(GET parts 1 interval)
	saturn_add_disc(vdp1_callback_${tag}
		SOURCES main.c
		IP_TITLE "SATURN-FULLSET VDP1 CB"
	)
	target_compile_definitions(vdp1_callback_${tag} PRIVATE "CALLBACK_INTERVAL=(${interval})")

	# The same mode with a render callback of 190 lines, the blend sample's, longer than the V blank, and the pad
	# read at every list (#437)
	saturn_add_disc(vdp1_callback_long_${tag}
		SOURCES main.c
		IP_TITLE "SATURN-FULLSET VDP1 CB LONG"
	)
	target_compile_definitions(vdp1_callback_long_${tag} PRIVATE "CALLBACK_INTERVAL=(${interval})"
		"CALLBACK_LINES=(190)")
endforeach()

# The automatic mode with every list synced inside the V blank, after VBLANK-IN (#437)
saturn_add_disc(vdp1_callback_vblank_auto
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET VDP1 CB VBLANK"
)
target_compile_definitions(vdp1_callback_vblank_auto PRIVATE "CALLBACK_INTERVAL=(0)" SYNC_IN_VBLANK)
