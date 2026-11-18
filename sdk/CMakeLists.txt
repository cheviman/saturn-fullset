# Name:         CMakeLists.txt
# Description:  Janus, the SDK: libyaul built with CMake (no make, no bash), the disc build, and the samples.
# Version:      0.1.0
# Created:      17-11-2026
# Modified:     18-11-2026
# Author:       Sebastian Toyos

# Configure with the Saturn toolchain, and the host tools (tools/) already built:
#   cmake -S sdk -B build/sdk -G Ninja --toolchain cmake/sh2eb-elf.cmake -DSATURN_HOST_TOOLS=build/tools
#   cmake --build build/sdk
# The toolchain path is relative to sdk/: CMake looks for a relative toolchain file in the build
# folder, then in the source folder, never in the folder the command runs from.

cmake_minimum_required(VERSION 3.21)
project(janus LANGUAGES C CXX ASM)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
	set(CMAKE_BUILD_TYPE Release CACHE STRING "Release or Debug, as libyaul's release.mk and debug.mk" FORCE)
endif()

# libyaul is the base and is not redone (docs/decisions.md): it is a submodule pinned to one
# commit, and its own build-files.mk says what gets compiled.
set(LIBYAUL_DIR "${CMAKE_CURRENT_SOURCE_DIR}/libyaul" CACHE PATH "The libyaul repository")
set(SATURN_HOST_TOOLS "" CACHE PATH "Where the host tools (satdisc) were built")

include(cmake/libyaul.cmake)
include(cmake/saturn.cmake)

option(SATURN_BUILD_SAMPLES "Build the samples" ON)
if(SATURN_BUILD_SAMPLES)
	add_subdirectory(samples/hello)
endif()
