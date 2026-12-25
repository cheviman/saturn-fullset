# Name:         CMakeLists.txt
# Description:  When libsgl copies the rotation parameter tables (#1041): sgl_rotation_copy makes the record's steps and
#               sgl_rotation_copy_each, the control, copies them at every V-blank-in. sdk/tests/sgl_rotation_copy.py
#               writes the lines, builds and runs both.
# Version:      0.1.0
# Created:      25-12-2026
# Modified:     25-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(sgl_rotation_copy LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
if(NOT LINES_DIR)
	message(FATAL_ERROR "LINES_DIR is not set: the folder of rotation_copy_lines.h (sgl_rotation_copy.py writes it)")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

foreach(_disc sgl_rotation_copy sgl_rotation_copy_each)
	saturn_add_disc(${_disc}
		SOURCES main.c
		LIBRARIES sgl
		IP_TITLE "SATURN-FULLSET SGL ROTATION COPY"
	)
	target_include_directories(${_disc} PRIVATE "${LINES_DIR}")
	target_compile_options(${_disc} PRIVATE -Werror)
endforeach()
target_compile_definitions(sgl_rotation_copy_each PRIVATE CONTROL_EACH)
