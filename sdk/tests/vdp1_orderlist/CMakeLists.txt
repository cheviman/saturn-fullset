# Name:         CMakeLists.txt
# Description:  The VDP1 order list test's project (#726, #727, #759): the program and its three controls, each with
#               one function as it was before its fix. sdk/tests/vdp1_orderlist.py configures it, runs the discs with
#               --sci-out and checks the lines the program prints.
# Version:      0.2.0
# Created:      13-12-2026
# Modified:     14-12-2026 (0.2.0: the control of _vdp1_dma_transfer's asserts before #759)
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/vdp1_orderlist -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(vdp1_orderlist LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

saturn_add_disc(vdp1_orderlist
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET VDP1 ORDERLIST"
)
target_compile_options(vdp1_orderlist PRIVATE -Werror)

# The controls: vdp1_cmdt_orderlist_alloc as it was before #726, vdp1_cmdt_orderlist_vram_patch as it was before
# #727, and _vdp1_dma_transfer's asserts as they were before #759 (main.c).
saturn_add_disc(vdp1_orderlist_control_alloc
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET VDP1 ORDERLIST ALLOC"
)
target_compile_options(vdp1_orderlist_control_alloc PRIVATE -Werror)
target_compile_definitions(vdp1_orderlist_control_alloc PRIVATE VDP1_ORDERLIST_CONTROL_ALLOC)

saturn_add_disc(vdp1_orderlist_control_patch
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET VDP1 ORDERLIST PATCH"
)
target_compile_options(vdp1_orderlist_control_patch PRIVATE -Werror)
target_compile_definitions(vdp1_orderlist_control_patch PRIVATE VDP1_ORDERLIST_CONTROL_PATCH)

saturn_add_disc(vdp1_orderlist_control_assert
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET VDP1 ORDERLIST ASSERT"
)
target_compile_options(vdp1_orderlist_control_assert PRIVATE -Werror)
target_compile_definitions(vdp1_orderlist_control_assert PRIVATE VDP1_ORDERLIST_CONTROL_ASSERT)
