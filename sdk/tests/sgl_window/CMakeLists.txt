# Name:         CMakeLists.txt
# Description:  libsgl's windows in VDP1 VRAM (#509): sgl_window on libsgl, and its two controls, each linking a copy of
#               libsgl's list.c with one thing broken, made at configure time as sgl_list's are (a list.c without the
#               text stops the configure): sgl_window_lag builds tables 1 and 2 from the window of the frame before,
#               sgl_window_words leaves a second window's unread words at 0. sdk/tests/sgl_window.py runs all three.
# Version:      0.1.0
# Created:      14-12-2026
# Modified:     14-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/sgl_window -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(sgl_window LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

set(_libsgl "${SATURN_SDK}/janus/libsgl")
set(_list_source "${_libsgl}/list.c")
file(READ "${_list_source}" _list)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_list_source}")

saturn_add_disc(sgl_window
	SOURCES main.c
	LIBRARIES sgl
	IP_TITLE "SATURN-FULLSET SGL WINDOW"
)
target_compile_options(sgl_window PRIVATE -Werror)

# The lag: the first window taken after the head is built, so the head has the frame before's.
set(_lag_from "\t_sgl_list.first_window = _sgl_list.windows[0];\n\t/* Each slSynch")
set(_lag_to "\t/* Each slSynch")
set(_lag_from_2 "\t_sgl_list_head();\n\tdraw_list_work_close(")
set(_lag_to_2 "\t_sgl_list_head();\n\t_sgl_list.first_window = _sgl_list.windows[0]; /* sgl_window_lag */\n\tdraw_list_work_close(")
# The words: the second window's unread words not written.
set(_words_from "\t_sgl_list_second_words();\n")
set(_words_to "\t/* sgl_window_words */\n")

foreach(_text IN ITEMS "${_lag_from}" "${_lag_from_2}" "${_words_from}")
	string(FIND "${_list}" "${_text}" _at)
	if(_at EQUAL -1)
		message(FATAL_ERROR "sgl_window's controls: ${_list_source} has no '${_text}' to change")
	endif()
endforeach()

string(REPLACE "${_lag_from}" "${_lag_to}" _lag "${_list}")
string(REPLACE "${_lag_from_2}" "${_lag_to_2}" _lag "${_lag}")
string(REPLACE "${_words_from}" "${_words_to}" _words "${_list}")
foreach(_name IN ITEMS lag words)
	# file(CONFIGURE) and not file(WRITE), which ends the lines with CR LF on Windows (tests/file).
	file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/list_${_name}.c" CONTENT "${_${_name}}" @ONLY)
	saturn_add_disc(sgl_window_${_name}
		SOURCES main.c "${CMAKE_CURRENT_BINARY_DIR}/list_${_name}.c"
		LIBRARIES sgl
		IP_TITLE "SATURN-FULLSET SGL WINDOW"
	)
	target_include_directories(sgl_window_${_name} PRIVATE "${_libsgl}")
endforeach()
