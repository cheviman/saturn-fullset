# Name:         CMakeLists.txt
# Description:  The errno of the allocator's NULLs test's project (#1231): main.c three times, as it is, with a rule
#               over several memories (MALLOC_ERRNO_RULE, #1202), and the control, which puts errno back after each
#               call. sdk/tests/malloc_errno.py configures it, runs the discs with --sci-out and checks the lines.
# Version:      0.1.0
# Created:      30-12-2026
# Modified:     30-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/malloc_errno -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(malloc_errno LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

foreach(_disc IN ITEMS malloc_errno malloc_errno_rule malloc_errno_control)
	saturn_add_disc(${_disc}
		SOURCES main.c
		FOLDERS "${CMAKE_CURRENT_SOURCE_DIR}/data"
		IP_TITLE "SATURN-FULLSET MALLOC ERRNO"
	)
	target_compile_options(${_disc} PRIVATE -Werror)
endforeach()
target_compile_definitions(malloc_errno_rule PRIVATE MALLOC_ERRNO_RULE)
target_compile_definitions(malloc_errno_control PRIVATE MALLOC_ERRNO_CONTROL)
