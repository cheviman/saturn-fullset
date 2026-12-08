# Name:         CMakeLists.txt
# Description:  The test of main's arguments (#499): a main(int, char *[]), a main(void), and the control, where main
#               is called the old way, with no arguments. sdk/tests/main_args.py configures it, runs the discs with
#               --sci-out and checks the lines the program prints.
# Version:      0.1.0
# Created:      08-12-2026
# Modified:     08-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/main_args -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(main_args LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# -Werror at the compile and at the link: the link is where LTO sees the program's main beside the declaration in
# Janus's start (kernel/sys/init.c) and warns when their types disagree (-Wlto-type-mismatch).
function(_main_args_disc name title)
	saturn_add_disc(${name} SOURCES main.c IP_TITLE "${title}")
	target_compile_options(${name} PRIVATE -Werror)
	target_link_options(${name} PRIVATE -Werror)
	if(ARGN)
		target_compile_definitions(${name} PRIVATE ${ARGN})
	endif()
endfunction()

_main_args_disc(main_args "SATURN-FULLSET MAIN ARGS")
_main_args_disc(main_args_void "SATURN-FULLSET MAIN VOID" MAIN_ARGS_VOID)
_main_args_disc(main_args_control "SATURN-FULLSET MAIN ARGS CONTROL" MAIN_ARGS_CONTROL)
