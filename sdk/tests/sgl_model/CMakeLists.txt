# Name:         CMakeLists.txt
# Description:  The test of when libsgl reads a model (#1043) and of its faces drawn on either SH-2 (#1044): one disc on
#               libsgl, whose lines sdk/tests/sgl_model.py reads over the SCI. SGL_MODEL_CONTROL builds it as the control.
# Version:      0.1.0
# Created:      25-12-2026
# Modified:     25-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/sgl_model -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(sgl_model LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

option(SGL_MODEL_CONTROL "the control: the points moved before the call, and a light the busy frames don't have" OFF)

saturn_add_disc(sgl_model
	SOURCES main.c reference.c
	LIBRARIES sgl
	IP_TITLE "SATURN-FULLSET SGL MODEL"
)
target_compile_options(sgl_model PRIVATE -Werror)
# draw_list_work_slave.h, for how many models the slave has drawn: libsgl's own state, which no program reads.
# libmic3d's folder, for the source reference.c compiles again.
target_include_directories(sgl_model PRIVATE "${SATURN_SDK}/janus/liblayer2d" "${SATURN_SDK}/janus/libmic3d")
if(SGL_MODEL_CONTROL)
	target_compile_definitions(sgl_model PRIVATE SGL_MODEL_CONTROL)
endif()
