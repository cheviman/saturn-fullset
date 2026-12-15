# Name:         CMakeLists.txt
# Description:  The disc of sdk/tests/cd_reads (#821): reads of a pattern file through the CD block, built and run by
#               sdk/tests/cd_reads.py, which writes the pattern file and passes its folder as CD_READS_DATA.
# Version:      0.1.0
# Created:      15-12-2026
# Modified:     15-12-2026
# Author:       Sebastian Toyos
#
#   cmake -S sdk/tests/cd_reads -B <build> -G <generator> --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DCD_READS_DATA=<folder with PAT.BIN>
#   	-DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(cd_reads LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
if(NOT CD_READS_DATA OR NOT EXISTS "${CD_READS_DATA}/PAT.BIN")
	message(FATAL_ERROR "CD_READS_DATA is not a folder holding PAT.BIN: sdk/tests/cd_reads.py writes it")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(cd_reads
	SOURCES main.c
	FILES "${CD_READS_DATA}/PAT.BIN"
	IP_TITLE "SATURN-FULLSET CD READS"
)
