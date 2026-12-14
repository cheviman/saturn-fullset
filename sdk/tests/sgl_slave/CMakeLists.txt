# Name:         CMakeLists.txt
# Description:  slSlaveFunc's test (#561): one disc on libsgl, whose lines sdk/tests/sgl_slave.py reads over the SCI
#               and checks against spec/sgl/system.md's slSlaveFunc. SGL_SLAVE_CONTROL builds it as the control, the
#               functions called on the master.
# Version:      0.1.0
# Created:      14-12-2026
# Modified:     14-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/sgl_slave -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(sgl_slave LANGUAGES C ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

option(SGL_SLAVE_CONTROL "the control: the functions called on the master, not through slSlaveFunc" OFF)

saturn_add_disc(sgl_slave
	SOURCES main.c
	LIBRARIES sgl
	IP_TITLE "SATURN-FULLSET SGL SLAVE"
)
target_compile_options(sgl_slave PRIVATE -Werror)
if(SGL_SLAVE_CONTROL)
	target_compile_definitions(sgl_slave PRIVATE SGL_SLAVE_CONTROL)
endif()
