# Name:         CMakeLists.txt
# Description:  The CD block and loading test's discs (#392, #393, #394, #409): one program built once for each thing it
#               does (CDL_DISC, cd_load_test.h). sdk/tests/cd_load.py writes the files they read, configures this
#               project against an SDK (today's, or the one before those issues for the controls), runs the discs and
#               checks their records.
# Version:      0.1.0
# Created:      01-12-2026
# Modified:     01-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/cd_load -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF
#   	-DCDL_FILES=<the folder cd_load.py wrote: LONG.QOA, SECT.BIN and BIG.BIN>
#   	-DCDL_DISCS=<the discs to build, of the names below>

cmake_minimum_required(VERSION 3.21)
project(cd_load LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
foreach(_file IN ITEMS LONG.QOA SECT.BIN BIG.BIN)
	if(NOT EXISTS "${CDL_FILES}/${_file}")
		message(FATAL_ERROR "CDL_FILES is not the folder cd_load.py writes (LONG.QOA, SECT.BIN, BIG.BIN)")
	endif()
endforeach()
if(NOT CDL_DISCS)
	message(FATAL_ERROR "CDL_DISCS names no disc")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# Whether this SDK has the calls #393 and #394 added: the same program checks them only where they are, so it builds
# against the SDK before them too (the controls).
file(READ "${SATURN_SDK}/janus/libbcl/bcl.h" _bcl)
if(_bcl MATCHES "bcl_lzsa2_decompress_service")
	set(_new 1)
else()
	set(_new 0)
endif()

foreach(_disc IN LISTS CDL_DISCS)
	# No LIBRARIES bcl: COMPRESSED links it (fs_load() is libbcl's).
	saturn_add_disc(cd_load_${_disc}
		SOURCES main.c
		LIBRARIES codec
		FILES "${CDL_FILES}/LONG.QOA" "${CDL_FILES}/SECT.BIN"
		COMPRESSED "${CDL_FILES}/BIG.BIN"
		IP_TITLE "SATURN-FULLSET CD LOAD"
	)
	string(TOUPPER "CDL_${_disc}" _name)
	target_compile_definitions(cd_load_${_disc} PRIVATE CDL_DISC=${_name} CDL_NEW=${_new})
	saturn_add_sound_driver(cd_load_${_disc})
endforeach()
