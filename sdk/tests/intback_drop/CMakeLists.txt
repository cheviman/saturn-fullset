# Name:         CMakeLists.txt
# Description:  The test project of a lost INTBACK answer (#443): a disc that masks the SMPC's interrupt for a field
#               and one that doesn't. sdk/tests/intback_drop.py configures it and reads what its discs write to the
#               debug port.
# Version:      0.1.0
# Created:      03-12-2026
# Modified:     03-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/intback_drop -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(intback_drop LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# One answer lost: the SMPC's interrupt masked across a VBLANK-IN
saturn_add_disc(intback_drop
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET INTBACK DROP"
)
target_compile_definitions(intback_drop PRIVATE "DROP=(1)")

# The same program without the mask: it must pass on any SDK, so that the drop disc failing on one is the lost answer
saturn_add_disc(intback_drop_none
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET INTBACK NONE"
)
target_compile_definitions(intback_drop_none PRIVATE "DROP=(0)")
