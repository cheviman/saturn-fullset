# Name:         CMakeLists.txt
# Description:  The CD block conformance disc (cheviman/saturn-chevoz#208): chevoz's tests/cd/conformance.cases, compiled
#               in by make_cases.py, run on the CD block of the machine the disc runs on.
# Version:      0.1.0
# Created:      26-12-2026
# Modified:     26-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/cd_conformance -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF
#   	[-DCD_CONFORMANCE_CASES=<conformance.cases>] [-DCD_CONFORMANCE_BREAK=<case>, the runner's control]

cmake_minimum_required(VERSION 3.21)
project(cd_conformance LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

set(CD_CONFORMANCE_CASES "${SATURN_SDK}/../emu/tests/cd/conformance.cases" CACHE FILEPATH "chevoz's conformance.cases")
set(CD_CONFORMANCE_BREAK "" CACHE STRING "A case whose expected answer is changed on purpose")
find_package(Python3 REQUIRED COMPONENTS Interpreter)

set(_break)
if(CD_CONFORMANCE_BREAK)
	set(_break --break ${CD_CONFORMANCE_BREAK})
endif()
add_custom_command(
	OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/cases.h" "${CMAKE_CURRENT_BINARY_DIR}/cases.txt"
	COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/make_cases.py" cases "${CD_CONFORMANCE_CASES}"
		"${CMAKE_CURRENT_BINARY_DIR}/cases.h" "${CMAKE_CURRENT_BINARY_DIR}/cases.txt" ${_break}
	DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/make_cases.py" "${CD_CONFORMANCE_CASES}"
	VERBATIM
)
add_custom_target(cd_conformance_cases DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/cases.h")

saturn_add_disc(cd_conformance
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET CD CASES"
)
add_dependencies(cd_conformance cd_conformance_cases)
target_include_directories(cd_conformance PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
