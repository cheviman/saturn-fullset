# Name:         CMakeLists.txt
# Description:  The SCI test's project (#149): an SH-2 program that sends a known text through the SCI of
#               both CPUs at two bit rates, built twice: with the transmitter enabled, and the control with
#               TE off. sdk/tests/sci_out.py configures it, runs both discs with --sci-out and checks the file.
# Version:      0.2.0
# Created:      22-11-2026
# Modified:     27-12-2026 (0.2.0: the log's rate at both clocks, #1079), 30-11-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/sci -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(sci_out LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

foreach(_te IN ITEMS 1 0)
	if(_te)
		set(_disc sci_out)
	else()
		set(_disc sci_out_control)
	endif()
	saturn_add_disc(${_disc}
		SOURCES main.c
		IP_TITLE "SATURN-FULLSET SCI"
	)
	target_compile_definitions(${_disc} PRIVATE SCI_TEST_TE=${_te})
endforeach()

# The log's own rate, by the CPU's clock (#1079).
saturn_add_disc(sci_rate
	SOURCES rate.c
	IP_TITLE "SATURN-FULLSET SCI RATE"
)
