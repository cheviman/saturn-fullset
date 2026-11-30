# Name:         CMakeLists.txt
# Description:  The SH-2 cache test project (#237): a disc whose slave reads X through its cache, the master changes
#               X, and the slave reads it again after each case's step, among them libyaul's area purge and Janus's;
#               and its control, where the master's change writes the old value again. sdk/tests/sh2_cache.py
#               configures it, runs it and checks the record.
# Version:      0.1.1
# Created:      27-11-2026
# Modified:     30-11-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/sh2_cache -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(sh2_cache LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(sh2_cache
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET SH2 CACHE"
)

# The control: the master's change writes the old value again, so every case that must give the new value gives
# the old one, and sh2_cache.py's checks of those cases must fail.
saturn_add_disc(sh2_cache_control
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET SH2 CACHE CONTROL"
)
target_compile_definitions(sh2_cache_control PRIVATE SH2_CACHE_CONTROL=1)
