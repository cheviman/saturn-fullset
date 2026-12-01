# Name:         CMakeLists.txt
# Description:  The QOA frames test's host half (#369): the disc's walk over a file with this machine's compiler, and
#               libcodec's C. sdk/tests/qoa_frames.py builds and runs it.
# Version:      0.1.0
# Created:      30-11-2026
# Modified:     30-11-2026
# Author:       Sebastian Toyos

#   cmake -S sdk/tests/qoa_frames/host -B <build> -DQOAF_LIBCODEC=<the folder of libcodec's sources>

cmake_minimum_required(VERSION 3.21)
project(qoa_frames_host LANGUAGES C)

set(CMAKE_C_STANDARD 11)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
	set(CMAKE_BUILD_TYPE Release)
endif()

add_executable(walk main.c ../walk.c "${QOAF_LIBCODEC}/qoa.c")
target_include_directories(walk PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.." "${QOAF_LIBCODEC}")
if(MSVC)
	target_compile_definitions(walk PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
# One place whatever the generator, so the script finds it.
set_target_properties(walk PROPERTIES
	RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
	RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/bin"
	RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}/bin")
