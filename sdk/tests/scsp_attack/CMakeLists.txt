# Name:         CMakeLists.txt
# Description:  The attack disc (cheviman/saturn-chevoz#220).
# Version:      0.1.0
# Created:      26-12-2026
# Modified:     26-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/scsp_attack -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(scsp_attack LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_m68k_program(scsp_attack_probe
	SOURCES vectors.sx probe.c
	INCLUDE_DIRECTORIES "${SATURN_SDK}/sound"
)
saturn_add_disc(scsp_attack
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET SCSP ATTACK"
)
saturn_embed_m68k_program(scsp_attack scsp_attack_probe)
