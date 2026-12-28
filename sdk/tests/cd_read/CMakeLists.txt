# Name:         CMakeLists.txt
# Description:  The background read test's discs (#682): one program built once for each thing it does (CDR_DISC,
#               cd_read_test.h). sdk/tests/cd_read.py writes the files they read, configures this project, runs the
#               discs and checks their records.
# Version:      0.5.0
# Created:      10-12-2026
# Modified:     28-12-2026 (0.5.0: the disc video, #1120); 21-12-2026 (0.4.0: the disc order, #943); 21-12-2026 (0.3.0: the disc alt, #940);
#               21-12-2026 (0.2.0: the discs cpu and work, #925); 10-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is (cd_load's): SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/cd_read -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF
#   	-DCDR_FILES=<the folder cd_read.py wrote: F64.BIN, F300.BIN, F1M.BIN, BIG.BIN and LONG.QOA>
#   	-DCDR_DISCS=<the discs to build, of bg, cpu, work, alt, order, sync, drive and video>
#   	[-DCDR_TAG=<the build's name on the screen, no spaces>]
#   	[-DCDR_EXPECT_F64=<hash> ... : the hashes the screen's verdict checks, cd_read.py's; 0 or unset for none]

cmake_minimum_required(VERSION 3.21)
project(cd_read LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
foreach(_file IN ITEMS F64.BIN F300.BIN F1M.BIN BIG.BIN LONG.QOA)
	if(NOT EXISTS "${CDR_FILES}/${_file}")
		message(FATAL_ERROR "CDR_FILES is not the folder cd_read.py writes (F64.BIN, F300.BIN, F1M.BIN, BIG.BIN, LONG.QOA)")
	endif()
endforeach()
if(NOT CDR_DISCS)
	message(FATAL_ERROR "CDR_DISCS names no disc")
endif()
if(NOT CDR_TAG)
	set(CDR_TAG "local")
endif()
foreach(_hash IN ITEMS F64 F300 F1M RANGE LOW PACKED)
	if(NOT CDR_EXPECT_${_hash})
		set(CDR_EXPECT_${_hash} 0)
	endif()
endforeach()
add_subdirectory("${SATURN_SDK}" sdk)

foreach(_disc IN LISTS CDR_DISCS)
	# No LIBRARIES bcl: COMPRESSED links it (fs_load() and fs_unpack() are libbcl's).
	saturn_add_disc(cd_read_${_disc}
		SOURCES main.c
		LIBRARIES codec layer2d
		FILES "${CDR_FILES}/F64.BIN" "${CDR_FILES}/F300.BIN" "${CDR_FILES}/F1M.BIN" "${CDR_FILES}/LONG.QOA"
		COMPRESSED "${CDR_FILES}/BIG.BIN"
		IP_TITLE "SATURN-FULLSET CD READ"
	)
	string(TOUPPER "CDR_${_disc}" _name)
	target_compile_definitions(cd_read_${_disc} PRIVATE CDR_DISC=${_name} CDR_TAG="${CDR_TAG}"
		CDR_EXPECT_F64=${CDR_EXPECT_F64} CDR_EXPECT_F300=${CDR_EXPECT_F300} CDR_EXPECT_F1M=${CDR_EXPECT_F1M}
		CDR_EXPECT_RANGE=${CDR_EXPECT_RANGE} CDR_EXPECT_LOW=${CDR_EXPECT_LOW}
		CDR_EXPECT_PACKED=${CDR_EXPECT_PACKED})
	saturn_add_sound_driver(cd_read_${_disc})
endforeach()
