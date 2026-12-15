# Name:         CMakeLists.txt
# Description:  The test of INTBACK's port 2 in 0-byte mode through smpc_smc_intback_call (#791): a disc that sends it
#               through the library, and its control, which sends as the call did before #791 (IREG1 masked to 7FH,
#               so P2MD 11 went out as 01). sdk/tests/smpc_intback_p2md.py configures it, runs the discs with
#               --sci-out and checks the lines the program prints.
# Version:      0.1.0
# Created:      15-12-2026
# Modified:     15-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/smpc_intback_p2md -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(smpc_intback_p2md LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(smpc_intback_p2md SOURCES main.c IP_TITLE "SATURN-FULLSET INTBACK P2MD")
target_compile_options(smpc_intback_p2md PRIVATE -Werror)

# INTBACK as smpc_smc_intback_call sent it before #791: it must fail the check, port 2's bytes come back in 0-byte mode
saturn_add_disc(smpc_intback_p2md_control SOURCES main.c IP_TITLE "SATURN-FULLSET INTBACK P2MD CTL")
target_compile_options(smpc_intback_p2md_control PRIVATE -Werror)
target_compile_definitions(smpc_intback_p2md_control PRIVATE SMPC_INTBACK_P2MD_CONTROL)
