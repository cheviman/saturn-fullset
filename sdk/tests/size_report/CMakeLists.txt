# Name:         CMakeLists.txt
# Description:  sdk/tests/size_report.py's project (#692): one program on a disc, with a linked picture and a picture in a
#               file of its own, built as it is or with one array more, and the same with no disc, each with the budgets
#               it is told.
# Version:      0.1.0
# Created:      24-12-2026
# Modified:     24-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is (tests/overlay is the same): SATURN_SDK is the repository's sdk/ folder.
#   cmake -S sdk/tests/size_report -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF
#   	[-DKNOWN_ARRAY=ON] [-DDISC_BUDGET=<saturn_budget's words>] [-DPROGRAM_BUDGET=<saturn_budget's words>]

cmake_minimum_required(VERSION 3.21)
project(size_report LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_asset_file(_picture "${SATURN_SDK}/samples/tiles/big.png" FORMAT tile8 CELL 16 NAME BIG.TIL)
saturn_add_disc(size_disc SOURCES main.c FILES "${_picture}" IP_TITLE "SATURN-FULLSET SIZE REPORT")
saturn_add_asset(size_disc "${SATURN_SDK}/samples/tiles/sheet.png" FORMAT sprite4 FRAME 12x10)
# One nothing uses: it isn't counted, and the report says so.
saturn_add_asset(size_disc "${SATURN_SDK}/samples/palette/cells16.png" FORMAT pal4)
if(KNOWN_ARRAY)
	target_compile_definitions(size_disc PRIVATE SIZE_REPORT_ARRAY)
	# Nothing in the program names it, so the link is told to keep it: a use would add its own code.
	target_link_options(size_disc PRIVATE -Wl,-u,_known_array)
endif()
saturn_add_program(size_program SOURCES main.c)
# A program with no IP.BIN names its own stacks (sdk/README.md, #235): saturn_add_disc's.
target_link_options(size_program PRIVATE -Wl,--defsym=___master_stack=0x06004000 -Wl,--defsym=___master_stack_end=0x06001E00
	-Wl,--defsym=___slave_stack=0x06001E00 -Wl,--defsym=___slave_stack_end=0x06000E00)
saturn_add_asset(size_program "${SATURN_SDK}/samples/tiles/sheet.png" FORMAT sprite4 FRAME 12x10)

if(DISC_BUDGET)
	saturn_budget(size_disc ${DISC_BUDGET})
endif()
if(PROGRAM_BUDGET)
	saturn_budget(size_program ${PROGRAM_BUDGET})
endif()
