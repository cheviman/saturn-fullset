# Name:         CMakeLists.txt
# Description:  A store of a file's chunks (cd-block/store.h, #1222): main.c built with its places in low work RAM
#               (cd_store_low), in the RAM cartridge (cd_store_cart) and in both (cd_store_both), and the two controls,
#               each with the store's source changed: cd_store_newest drops the chunk asked for last, kept or not, and
#               cd_store_coming gives a place that is still being read. sdk/tests/cd_store.py writes the file they read,
#               builds them, runs them and checks their lines.
# Version:      0.1.0
# Created:      29-12-2026
# Modified:     29-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is (cd_load's): SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
cmake_minimum_required(VERSION 3.21)
project(cd_store LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
if(NOT EXISTS "${CDST_FILES}/CHUNKS.BIN")
	message(FATAL_ERROR "CDST_FILES is not the folder cd_store.py writes (CHUNKS.BIN)")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

set(_cd_block "${SATURN_SDK}/janus/libjanus/scu/bus/a/cs2/cd-block")
set(_source "${_cd_block}/cd-block/store.c")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_source}")

# The store's source with one thing changed, made at configure time (tests/jobs) and linked in place of the library's: a
# source without the text stops the configure.
function(_control name from to)
	file(READ "${_source}" _text)
	# Lines may end with CR LF on a checkout of Windows.
	string(REPLACE "\r\n" "\n" _text "${_text}")
	string(FIND "${_text}" "${from}" _at)
	if(_at EQUAL -1)
		message(FATAL_ERROR "${name}: ${_source} has no '${from}' to change")
	endif()
	string(REPLACE "${from}" "${to}" _text "${_text}")
	# file(CONFIGURE) and not file(WRITE), which ends the lines with CR LF on Windows (tests/file).
	file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/${name}.c" CONTENT "${_text}" @ONLY NEWLINE_STYLE UNIX)
endfunction()

_control(store_newest_1 "const uint32_t place = store->oldest;" "const uint32_t place = store->newest;")
set(_one "${_source}")
set(_source "${CMAKE_CURRENT_BINARY_DIR}/store_newest_1.c")
_control(store_newest
	"if ((place == NO_PLACE) || ((store->picture - store->places[place].used) < store->kept_pictures)) {"
	"if (place == NO_PLACE) {")
set(_source "${_one}")
_control(store_coming
	"if ((place >= WANTED) || (store->places[place].state != PLACE_FULL)) {"
	"if ((place < WANTED) && (store->places[place].state == PLACE_COMING)) {\n\t\treturn _address(store, place);\n\t}\n\tif ((place >= WANTED) || (store->places[place].state != PLACE_FULL)) {")

# name, the memory, the control's source or empty
function(_disc name memory control)
	set(_sources main.c)
	if(control)
		list(APPEND _sources "${CMAKE_CURRENT_BINARY_DIR}/${control}.c")
	endif()
	saturn_add_disc(${name}
		SOURCES ${_sources}
		FILES "${CDST_FILES}/CHUNKS.BIN"
		IP_TITLE "SATURN-FULLSET CD STORE"
	)
	target_compile_definitions(${name} PRIVATE CDST_MEMORY=${memory})
	target_compile_options(${name} PRIVATE -Werror)
endfunction()

_disc(cd_store_low 1 "")
_disc(cd_store_cart 2 "")
_disc(cd_store_both 3 "")
_disc(cd_store_newest 1 store_newest)
_disc(cd_store_coming 1 store_coming)
