# Name:         CMakeLists.txt
# Description:  The fs_load test's project (#34): one disc whose corpus files the build packs (COMPRESSED), with
#               the same files as they are in PLAIN/ and the controls in CTL/; its program loads each with
#               fs_load() and checks it. sdk/tests/fs_load.py writes the corpus (compress.py's), the controls and
#               corpus.h, configures this project with FSLOAD_CORPUS, runs the disc and reads the record.
# Version:      0.1.1
# Created:      29-11-2026
# Modified:     30-11-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/fs_load -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF
#   	-DFSLOAD_CORPUS=<the folder fs_load.py wrote: corpus.h, RAW/, PLAIN/ and CTL/>

cmake_minimum_required(VERSION 3.21)
project(fs_load LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
foreach(_folder IN ITEMS RAW PLAIN CTL)
	if(NOT FSLOAD_CORPUS OR NOT IS_DIRECTORY "${FSLOAD_CORPUS}/${_folder}")
		message(FATAL_ERROR "FSLOAD_CORPUS is not the folder fs_load.py writes (corpus.h, RAW/, PLAIN/, CTL/)")
	endif()
endforeach()
if(NOT EXISTS "${FSLOAD_CORPUS}/corpus.h")
	message(FATAL_ERROR "FSLOAD_CORPUS is not the folder fs_load.py writes (corpus.h, RAW/, PLAIN/, CTL/)")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# The corpus as the build packs it: COMPRESSED, so the disc is made by the SDK's build from the files as they are.
# Sorted, so the disc's root lists them in the same order on every system.
file(GLOB _corpus CONFIGURE_DEPENDS "${FSLOAD_CORPUS}/RAW/*.BIN")
list(SORT _corpus)

# No LIBRARIES bcl: COMPRESSED links it (fs_load() is libbcl's).
saturn_add_disc(fs_load
	SOURCES main.c
	COMPRESSED ${_corpus}
	FOLDERS "${FSLOAD_CORPUS}/PLAIN" "${FSLOAD_CORPUS}/CTL"
	IP_TITLE "SATURN-FULLSET FS_LOAD"
)
# corpus.h is beside the corpus, fs_load_test.h beside main.c.
target_include_directories(fs_load PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${FSLOAD_CORPUS}")
