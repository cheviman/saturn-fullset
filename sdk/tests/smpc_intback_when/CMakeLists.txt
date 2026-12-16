# Name:         CMakeLists.txt
# Description:  When INTBACK may go out: INTBACK at 300 us before V-BLANK-IN, at it and 600 us after it.
#               smpc_intback_when (#744) sends Janus's (status and pads, not optimized) and counts the status,
#               the RTC and the pads; smpc_intback_when_ope0 (#826) sends libsgl's (pads alone, optimized) and
#               counts the pads and whether they came after V-BLANK-IN, with -300 us as the control.
#               For a console run through SAROO; their SCI lines let the native run them too.
# Version:      0.2.0
# Created:      13-12-2026
# Modified:     16-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/smpc_intback_when -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(smpc_intback_when LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(smpc_intback_when SOURCES main.c IP_TITLE "SATURN-FULLSET INTBACK WHEN")
target_compile_options(smpc_intback_when PRIVATE -Werror)
saturn_add_disc(smpc_intback_when_ope0 SOURCES ope0.c IP_TITLE "SATURN-FULLSET INTBACK OPE0")
target_compile_options(smpc_intback_when_ope0 PRIVATE -Werror)
