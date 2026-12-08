# Name:         CMakeLists.txt
# Description:  The test of C11's atomics on Janus (#497): libjanus's __atomic and __sync functions, and two races of
#               atomic_fetch_add, against an interrupt and against the other CPU; and its control, whose
#               __atomic_fetch_add_4 protects nothing. sdk/tests/atomics.py configures it, runs the discs with
#               --sci-out and checks the lines the program prints.
# Version:      0.1.0
# Created:      08-12-2026
# Modified:     08-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/atomics -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(atomics LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# With the toolchain's own flags and no atomic model: the calls GCC makes for the SH-2 by default are the ones
# libjanus has to give (the link is the first check). -Werror at the compile and the link: a declaration of a
# function that GCC takes for another type than its builtin's warns (-Wbuiltin-declaration-mismatch).
saturn_add_disc(atomics SOURCES main.c IP_TITLE "SATURN-FULLSET ATOMICS")
target_compile_options(atomics PRIVATE -Werror)
target_link_options(atomics PRIVATE -Werror)

saturn_add_disc(atomics_control SOURCES main.c IP_TITLE "SATURN-FULLSET ATOMICS CONTROL")
target_compile_options(atomics_control PRIVATE -Werror)
target_link_options(atomics_control PRIVATE -Werror)
target_compile_definitions(atomics_control PRIVATE ATOMICS_CONTROL)
