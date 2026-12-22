# Name:         CMakeLists.txt
# Description:  driver_paths' project (#931): one disc that runs each driver path cut for speed beside the code it
#               replaced, and its control, whose copies of the new paths are broken. sdk/tests/driver_paths.py
#               configures it, runs both and judges them.
# Version:      0.1.0
# Created:      21-12-2026
# Modified:     21-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/driver_paths -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(driver_paths LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(driver_paths
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET DRIVER PATHS"
)
saturn_add_disc(driver_paths_control
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET DRIVER PATHS CONTROL"
)
target_compile_definitions(driver_paths_control PRIVATE DRIVER_PATHS_CONTROL=1)
