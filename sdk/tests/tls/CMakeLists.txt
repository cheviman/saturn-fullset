# Name:         CMakeLists.txt
# Description:  The thread-local storage test project (#48): a disc whose master and slave each read and write their
#               thread-local variables and errno and leave what they saw in VDP2 VRAM, and its control, where the
#               slave takes the master's block. sdk/tests/tls.py configures it, runs it and checks the record.
# Version:      0.1.2
# Created:      24-11-2026
# Modified:     30-11-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/tls -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(tls LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(tls
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET TLS"
)

# The control: the slave points its GBR at the master's block before it reads anything, so each CPU sees what the
# other wrote, and tls.py's ten checks of it must fail, each with the other CPU's value (#378).
saturn_add_disc(tls_control_shared
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET TLS CONTROL"
)
target_compile_definitions(tls_control_shared PRIVATE TLS_CONTROL_SHARED)
