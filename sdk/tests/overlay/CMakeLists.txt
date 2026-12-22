# Name:         CMakeLists.txt
# Description:  sdk/tests/overlay.py's project (#905): a disc whose resident code loads three overlays in turn, their
#               region in low work RAM, the same disc with the region in high work RAM, the same program loading them
#               in the background while it counts its frames, with a big one too (#908), and two programs that must not
#               link: an overlay bigger than its region (and the same overlay in a region it fits, its control) and an
#               overlay that calls another.
# Version:      0.2.0
# Created:      21-12-2026
# Modified:     21-12-2026 (0.2.0: overlay_background, #908); 21-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is (tests/lwram_sections is the same): SATURN_SDK is the repository's sdk/ folder.
#   cmake -S sdk/tests/overlay -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF
# overlay.py builds overlay_disc, overlay_high_disc, overlay_background_disc and overlay_big_fits_bin, then each of the
# two that must not link alone.

cmake_minimum_required(VERSION 3.21)
project(overlay LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# The three overlays, the same for the three discs: a program's overlays are its own (saturn_add_overlay names it).
foreach(_program IN ITEMS overlay overlay_high overlay_background)
	saturn_add_overlay(${_program} ALPHA SOURCES alpha.c)
	saturn_add_overlay(${_program} BETA SOURCES beta.c)
	saturn_add_overlay(${_program} GAMMA SOURCES gamma.c)
endforeach()

# 32 KB: each overlay is some 200 bytes, so the region's size is the one given, not the largest overlay's.
saturn_add_disc(overlay
	SOURCES main.c
	OVERLAY_REGION LOW 0x8000
	IP_TITLE "SATURN-FULLSET OVERLAY")

saturn_add_disc(overlay_high
	SOURCES main.c
	OVERLAY_REGION HIGH 0x8000
	IP_TITLE "SATURN-FULLSET OVERLAY HIGH")

# The same program with its loads in the background (#908), and DELTA, 64 KB, whose load takes many frames: its region
# is 96 KB.
saturn_add_overlay(overlay_background DELTA SOURCES delta.c)
saturn_add_disc(overlay_background
	SOURCES main.c
	OVERLAY_REGION LOW 0x18000
	IP_TITLE "SATURN-FULLSET OVERLAY BACKGROUND")
target_compile_definitions(overlay_background PRIVATE OVERLAY_TEST_BACKGROUND)

# An overlay of 4 KB of table: in a region of 1 KB it must not link; in one of 8 KB it does (the control).
saturn_add_overlay(overlay_too_big BIG SOURCES big.c)
saturn_add_program(overlay_too_big
	SOURCES failing.c
	OVERLAY_REGION LOW 0x400)
saturn_add_overlay(overlay_big_fits BIG SOURCES big.c)
saturn_add_program(overlay_big_fits
	SOURCES failing.c
	OVERLAY_REGION LOW 0x2000)

# CROSSA calls CROSSB's function: ld's NOCROSSREFS must stop the link.
saturn_add_overlay(overlay_cross CROSSA SOURCES cross_a.c)
saturn_add_overlay(overlay_cross CROSSB SOURCES cross_b.c)
saturn_add_program(overlay_cross
	SOURCES cross.c
	OVERLAY_REGION HIGH 0x1000)

# A program alone has no IP.BIN to give its stacks (saturn.cmake): saturn_add_disc's defaults.
foreach(_program IN ITEMS overlay_too_big overlay_big_fits overlay_cross)
	target_link_options(${_program} PRIVATE
		"-Wl,--defsym=___master_stack=0x06004000" "-Wl,--defsym=___master_stack_end=0x06001E00"
		"-Wl,--defsym=___slave_stack=0x06001E00" "-Wl,--defsym=___slave_stack_end=0x06000E00")
endforeach()
