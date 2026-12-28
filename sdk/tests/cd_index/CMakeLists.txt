# Name:         CMakeLists.txt
# Description:  The discs of a folder's files found from memory (#1115): cd_index, and its control with no index.
# Version:      0.1.0
# Created:      28-12-2026
# Modified:     28-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory. CD_INDEX_FILES is
# the folder cd_index.py writes the disc's files in.

cmake_minimum_required(VERSION 3.21)
project(cd_index LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
file(GLOB _files "${CD_INDEX_FILES}/*.*")
if(NOT _files)
	message(FATAL_ERROR "CD_INDEX_FILES is not a folder with the disc's files: sdk/tests/cd_index.py writes it")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

foreach(_disc IN ITEMS cd_index cd_index_none)
	saturn_add_disc(${_disc}
		SOURCES main.c
		FILES ${_files}
		IP_TITLE "SATURN-FULLSET CD INDEX"
	)
	target_compile_options(${_disc} PRIVATE -Werror)
endforeach()
target_compile_definitions(cd_index_none PRIVATE CD_INDEX_NONE)
