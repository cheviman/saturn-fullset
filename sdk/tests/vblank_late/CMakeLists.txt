# Name:         CMakeLists.txt
# Description:  The test project of #1006: V-blank-in callbacks that last past the V-blank-out. sdk/tests/vblank_late.py
#               configures it and reads its disc's debug port.
# Version:      0.2.0
# Created:      24-12-2026
# Modified:     24-12-2026 (0.2.0: vblank_late_console, #1011)
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/vblank_late -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(vblank_late LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(vblank_late
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET VBLANK LATE"
)

# The same for a console (#1011): nothing written to the debug port, and the cases on the screen, for a photo.
saturn_add_disc(vblank_late_console
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET VBLANK LATE"
)
target_compile_definitions(vblank_late_console PRIVATE VBLANK_LATE_CONSOLE=1)
