# Name:         CMakeLists.txt
# Description:  The discs of sdk/tests/file_reads (#911): fread of a pattern file through Janus's read(), built and
#               run by sdk/tests/file_reads.py, which writes the pattern file and the control's copy (one byte
#               changed) and passes their folders as FILE_READS_DATA and FILE_READS_CONTROL.
# Version:      0.1.0
# Created:      21-12-2026
# Modified:     21-12-2026
# Author:       Sebastian Toyos
#
#   cmake -S sdk/tests/file_reads -B <build> -G <generator> --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DFILE_READS_DATA=<folder with PATTERN.BIN>
#   	-DFILE_READS_CONTROL=<folder with the control's PATTERN.BIN> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(file_reads LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
foreach(_folder IN ITEMS FILE_READS_DATA FILE_READS_CONTROL)
	if(NOT ${_folder} OR NOT EXISTS "${${_folder}}/PATTERN.BIN")
		message(FATAL_ERROR "${_folder} is not a folder holding PATTERN.BIN: sdk/tests/file_reads.py writes it")
	endif()
endforeach()
add_subdirectory("${SATURN_SDK}" sdk)

foreach(_disc IN ITEMS file_reads file_reads_control)
	if(_disc STREQUAL "file_reads")
		set(_file "${FILE_READS_DATA}/PATTERN.BIN")
	else()
		set(_file "${FILE_READS_CONTROL}/PATTERN.BIN")
	endif()
	saturn_add_disc(${_disc}
		SOURCES main.c
		FILES "${_file}"
		IP_TITLE "SATURN-FULLSET FILE READS"
	)
endforeach()
