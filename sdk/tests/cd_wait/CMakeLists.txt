# Name:         CMakeLists.txt
# Description:  The disc of sdk/tests/cd_wait (#834): when the CD block answers WAIT to Get Then Delete Sector Data and
#               End Data Transfer, built and run by sdk/tests/cd_wait.py, which writes the pattern file and passes its
#               folder as CD_PROBE_DATA.
# Version:      0.1.0
# Created:      16-12-2026
# Modified:     16-12-2026
# Author:       Sebastian Toyos
#
#   cmake -S sdk/tests/cd_wait -B <build> -G <generator> --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DCD_PROBE_DATA=<folder with PAT.BIN>
#   	-DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(cd_wait LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
if(NOT CD_PROBE_DATA OR NOT EXISTS "${CD_PROBE_DATA}/PAT.BIN")
	message(FATAL_ERROR "CD_PROBE_DATA is not a folder holding PAT.BIN: sdk/tests/cd_wait.py writes it")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(cd_wait
	SOURCES main.c ../cd_probe/cd_probe.c
	FILES "${CD_PROBE_DATA}/PAT.BIN"
	IP_TITLE "SATURN-FULLSET CD WAIT"
)
