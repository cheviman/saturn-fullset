# Name:         CMakeLists.txt
# Description:  The test project of #741: each setter of a handler an interrupt calls, the last thing before an idle
#               loop, under LTO (Janus's discs are built with it). One disc a setter (main.c's TEST_SETTER).
#               sdk/tests/isr_setters.py configures it and reads its discs' debug port.
# Version:      0.1.0
# Created:      13-12-2026
# Modified:     13-12-2026
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/isr_setters -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(isr_setters LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# The tags isr_setters.py runs, each with main.c's TEST_SETTER
foreach(setter IN ITEMS vblank_in:VBLANK_IN vblank_out:VBLANK_OUT vblank_in_after:VBLANK_IN_AFTER
		vdp1_render:VDP1_RENDER vdp_dma:VDP_DMA scu_dma_end:SCU_DMA_END cpu_dmac:CPU_DMAC frt_ovi:FRT_OVI
		frt_oca:FRT_OCA frt_ocb:FRT_OCB wdt:WDT divu:DIVU)
	string(REPLACE ":" ";" parts "${setter}")
	list(GET parts 0 tag)
	list(GET parts 1 define)
	saturn_add_disc(isr_setters_${tag}
		SOURCES main.c
		IP_TITLE "SATURN-FULLSET ISR SETTERS"
	)
	target_compile_definitions(isr_setters_${tag} PRIVATE "TEST_SETTER=(TEST_SETTER_${define})")
endforeach()
