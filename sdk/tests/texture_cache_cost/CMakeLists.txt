# Name:         CMakeLists.txt
# Description:  What the 2D layer's texture cache costs (#968): a disc that times texture_cache_add with 100, 400 and
#               1400 textures held, its records in high and in low work RAM, when a gap fits, when it evicts and when
#               it fails, and a walk of the textures as its control; and texture_cache_add_end (#988) with 150 and
#               600 held. sdk/tests/texture_cache_cost.py configures it, builds it and runs it.
# Version:      0.2.0
# Created:      21-12-2026
# Modified:     23-12-2026 (0.2.0: texture_cache_add_end's cases, in main.c, #988)
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/texture_cache_cost -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(texture_cache_cost LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(texture_cache_cost
	SOURCES main.c
	LIBRARIES layer2d
	IP_TITLE "SATURN-FULLSET TEXTURE CACHE COST"
)
