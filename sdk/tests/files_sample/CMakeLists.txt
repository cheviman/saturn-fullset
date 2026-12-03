# Name:         CMakeLists.txt
# Description:  The files sample's test discs (#80): sdk/samples/files's main.c with its entry pool filled with
#               '#', as a console's work RAM may hold anything where the emulator's starts zeroed.
#               files_few: a root shorter than the view, with a name of all 8.3 characters, one with no
#               extension and a folder. files_unchecked, its control: the same without the sample's check of
#               the list's end. files_many: 150 files, past the 127 an 8-bit cursor counts.
#               sdk/tests/files_sample.py configures it, runs the discs and reads their screens.
# Version:      0.1.0
# Created:      03-12-2026
# Modified:     03-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/files_sample -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(files_sample LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

set(_main "${CMAKE_CURRENT_SOURCE_DIR}/../../samples/files/main.c")

function(_file_of out name)
	file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/${name}" CONTENT "${name}\n" @ONLY NEWLINE_STYLE UNIX)
	set(${out} "${CMAKE_CURRENT_BINARY_DIR}/${name}" PARENT_SCOPE)
endfunction()

set(_few "")
foreach(_name IN ITEMS ABCDEFGH.TXT NOEXT Z.TXT)
	_file_of(_path ${_name})
	list(APPEND _few "${_path}")
endforeach()
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/SUBDIR/IN.TXT" CONTENT "IN.TXT\n" @ONLY NEWLINE_STYLE UNIX)

set(_many "")
foreach(_i RANGE 100 249)
	_file_of(_path "G${_i}.DAT")
	list(APPEND _many "${_path}")
endforeach()

# '#' (23H), a character the font draws
set(_pool FILES_POOL_FILL=0x23)

foreach(_disc IN ITEMS files_few files_unchecked)
	saturn_add_disc(${_disc}
		SOURCES "${_main}"
		FILES ${_few}
		FOLDERS "${CMAKE_CURRENT_BINARY_DIR}/SUBDIR"
		LIBRARIES menu
		IP_TITLE "SATURN-FULLSET FILES"
	)
	target_compile_definitions(${_disc} PRIVATE ${_pool})
endforeach()
target_compile_definitions(files_unchecked PRIVATE FILES_CONTROL_UNCHECKED)

saturn_add_disc(files_many
	SOURCES "${_main}"
	FILES ${_many}
	LIBRARIES menu
	IP_TITLE "SATURN-FULLSET FILES"
)
target_compile_definitions(files_many PRIVATE ${_pool})
