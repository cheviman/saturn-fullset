# Name:         CMakeLists.txt
# Description:  The test project of #788: Janus's frame transfer list (vdp.h's vdp_dma_*) and libsgl's slTransferEntry
#               over it; of #795-#797 and #800: Janus's direct copy, the list's longest transfer, the queue's
#               refusals and allocators; and of #823, #824 and #828: the library's callers of a full list, and the
#               level scu_dma_level_unused_get gives; and of #838: copies started from main code on the levels the
#               V-blank-in uses; and of #851: a level's end request taken after its next transfer started.
#               sdk/tests/dma_list.py configures it and reads its discs' debug port.
# Version:      0.7.0
# Created:      14-12-2026
# Modified:     15-12-2026 (0.2.0: the dma_direct discs, #795-#797, #800)
#               15-12-2026 (0.3.0: dma_direct_enqueue_old, #809's control)
#               16-12-2026 (0.4.0: the dma_callers, dma_text and dma_level discs, #823, #824, #828)
#               16-12-2026 (0.5.0: the dma_race discs, #838)
#               17-12-2026 (0.6.0: the dma_stale discs, #851)
#               21-12-2026 (0.7.0: dma_stale_screen and dma_stale_old_screen, the console's pair, #863)
# Author:       Sebastian Toyos

# A project outside sdk/, as a game is: SATURN_SDK is the repository's sdk/ folder, added as subdirectory.
#   cmake -S sdk/tests/dma_list -B <build> -G Ninja --toolchain <sdk>/cmake/sh2eb-elf.cmake
#   	-DSATURN_SDK=<sdk> -DSATURN_HOST_TOOLS=<tools build> -DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF

cmake_minimum_required(VERSION 3.21)
project(dma_list LANGUAGES C CXX ASM)

if(NOT SATURN_SDK)
	message(FATAL_ERROR "SATURN_SDK is not set: the repository's sdk/ folder")
endif()
add_subdirectory("${SATURN_SDK}" sdk)

# dma_list: copies into VDP2 VRAM and into work RAM-H, counts 1 to 8 and 12, every byte checked, with the list's
# room set to 20 and each copy's write step from its destination (main.c). The controls, the same copies with one
# step for all of them: dma_list_stride2, SGL's 2 bytes (DMA_LIST_STRIDE_2), where on the console the copies of more
# than 4 bytes into work RAM-H don't arrive whole (spec/sgl/system.md, slTransferEntry); dma_list_stride4, 4 bytes
# (DMA_LIST_STRIDE_4), where the copies of more than 2 bytes into VDP2 VRAM can't, the B-bus taking 16 bits a write.
saturn_add_disc(dma_list
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET DMA LIST"
)
saturn_add_disc(dma_list_stride2
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET DMA LIST"
)
target_compile_definitions(dma_list_stride2 PRIVATE DMA_LIST_STRIDE_2)
saturn_add_disc(dma_list_stride4
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET DMA LIST"
)
target_compile_definitions(dma_list_stride4 PRIVATE DMA_LIST_STRIDE_4)

# sgl_transfer: libsgl's slTransferEntry, true while the frame has room, false for the 21st call and for a count of
# 0, the 20 copies arrived, and SGL's 2-byte step, libsgl's SGL exception (sgl.c). sgl_transfer_control, the control:
# the list given Janus's own settings back after slInitSystem (SGL_TRANSFER_CONTROL), room for 21 and each copy's
# step from its destination: the 21st call must be taken and the step check must fail.
saturn_add_disc(sgl_transfer
	SOURCES sgl.c
	LIBRARIES sgl
	IP_TITLE "SATURN-FULLSET DMA LIST"
)
saturn_add_disc(sgl_transfer_control
	SOURCES sgl.c
	LIBRARIES sgl
	IP_TITLE "SATURN-FULLSET DMA LIST"
)
target_compile_definitions(sgl_transfer_control PRIVATE SGL_TRANSFER_CONTROL)

# dma_direct (direct.c): Janus's direct copy, scu_dma_transfer, into VDP2 VRAM and into work RAM-H with counts 1 to 8,
# 12 and 16, every byte checked (#795); one transfer of 7104 bytes through the frame's list, and the same count direct
# on level 1, which moves 3008 of them (its 12-bit count, the known case) (#796); a queue's refusals past 100000H (#797)
# and its allocators, each call passing on the functions it was given (#800). The controls, scu_dma_transfer's handle
# as it was before #795 with one write step for every destination: dma_direct_stride2, 2 bytes, where on the console
# the copies of more than 4 bytes into work RAM-H don't arrive whole (spec/sgl/system.md, slTransferEntry; the native
# until #785); dma_direct_stride4, 4 bytes, where the copies of more than 2 bytes into VDP2 VRAM can't.
# vdp_dma_enqueue's answer for a list without room, all of a split copy or none (#809); dma_direct_enqueue_old, its
# control, calls it as it was before, a refused part dropped and nothing returned.
saturn_add_disc(dma_direct
	SOURCES direct.c
	IP_TITLE "SATURN-FULLSET DMA LIST"
)
saturn_add_disc(dma_direct_stride2
	SOURCES direct.c
	IP_TITLE "SATURN-FULLSET DMA LIST"
)
target_compile_definitions(dma_direct_stride2 PRIVATE DMA_DIRECT_STRIDE_2)
saturn_add_disc(dma_direct_stride4
	SOURCES direct.c
	IP_TITLE "SATURN-FULLSET DMA LIST"
)
target_compile_definitions(dma_direct_stride4 PRIVATE DMA_DIRECT_STRIDE_4)
saturn_add_disc(dma_direct_enqueue_old
	SOURCES direct.c
	IP_TITLE "SATURN-FULLSET DMA LIST"
)
target_compile_definitions(dma_direct_enqueue_old PRIVATE DMA_DIRECT_ENQUEUE_OLD)

# dma_callers (callers.c): the libraries' own callers of vdp_dma_enqueue against a full list: a window's line table,
# the back screen's and line colour's tables and dbgio's text, sent by a later call (#823). dma_callers_old, the
# control: window.c and dbgio's vdp2.c with the answer of the queue taken as yes, as before. old_*.c are linked
# instead of the archives' files.
saturn_add_disc(dma_callers
	SOURCES callers.c
	LIBRARIES layer2d
	IP_TITLE "SATURN-FULLSET DMA LIST"
)
saturn_add_disc(dma_callers_old
	SOURCES callers.c old_window.c old_dbgio.c
	LIBRARIES layer2d
	IP_TITLE "SATURN-FULLSET DMA LIST"
)
target_compile_definitions(dma_callers_old PRIVATE DMA_CALLERS_OLD)

# dma_text (text_load.c): text_vdp1_load on a list with room for one of its two loads (#824). dma_text_old, the control:
# text.c asking for no room, as before (old_text.c).
saturn_add_disc(dma_text
	SOURCES text_load.c
	LIBRARIES layer2d
	IP_TITLE "SATURN-FULLSET DMA LIST"
)
saturn_add_disc(dma_text_old
	SOURCES text_load.c old_text.c
	LIBRARIES layer2d
	IP_TITLE "SATURN-FULLSET DMA LIST"
)
target_compile_definitions(dma_text_old PRIVATE DMA_TEXT_OLD)

# dma_level (level.c): scu_dma_level_unused_get and libmic3d's gst_put over it (#828). dma_level_old, the control: the
# function as it was before (old_scu_dma.c). dma_level_held: gst.c with its transfer's start held over a V-blank-in
# (gst_held.c), the put arriving behind its interrupt mask; dma_level_unmasked, its control, the mask compiled out.
saturn_add_disc(dma_level
	SOURCES level.c
	LIBRARIES mic3d
	IP_TITLE "SATURN-FULLSET DMA LIST"
)
saturn_add_disc(dma_level_old
	SOURCES level.c old_scu_dma.c
	LIBRARIES mic3d
	IP_TITLE "SATURN-FULLSET DMA LIST"
)
target_compile_definitions(dma_level_old PRIVATE DMA_LEVEL_OLD)
saturn_add_disc(dma_level_held
	SOURCES level.c gst_held.c
	LIBRARIES mic3d
	IP_TITLE "SATURN-FULLSET DMA LIST"
)
target_compile_definitions(dma_level_held PRIVATE DMA_LEVEL_HELD)
saturn_add_disc(dma_level_unmasked
	SOURCES level.c gst_held.c
	LIBRARIES mic3d
	IP_TITLE "SATURN-FULLSET DMA LIST"
)
target_compile_definitions(dma_level_unmasked PRIVATE DMA_LEVEL_UNMASKED)

# dma_race (race.c): copies started from main code on levels 0, 1 and 2, and through liblayer2d's send on level 1,
# while the V-blank-in sets levels 1 and 2 up for the frame's list and VDP2's registers, each start held over a
# V-blank-in (race_hold.h, race_scu_dma.c), 600 fields a level, every longword checked; and a long copy on levels 1
# and 2 that the V-blank-in finds running (#838). dma_race_old, the control: scu_dma_transfer and liblayer2d's send as
# they were at e5ddb5f8, started unmasked (old_scu_dma_race.c, old_draw_list_work_bus.c).
saturn_add_disc(dma_race
	SOURCES race.c race_scu_dma.c
	LIBRARIES layer2d
	IP_TITLE "SATURN-FULLSET DMA LIST"
)
saturn_add_disc(dma_race_old
	SOURCES race.c old_scu_dma_race.c old_draw_list_work_bus.c
	LIBRARIES layer2d
	IP_TITLE "SATURN-FULLSET DMA LIST"
)
target_compile_definitions(dma_race_old PRIVATE DMA_RACE_OLD)

# dma_race_free (race.c): dma_race_old's library with the race held (the control) and free, on the screen, for a
# console (cheviman/saturn-chevoz#290)
saturn_add_disc(dma_race_free
	SOURCES race.c old_scu_dma_race.c old_draw_list_work_bus.c
	LIBRARIES layer2d
	IP_TITLE "SATURN-FULLSET DMA LIST"
)
target_compile_definitions(dma_race_free PRIVATE DMA_RACE_OLD DMA_RACE_FREE DMA_LIST_SCREEN)

# dma_stale (stale.c): on each level, a short copy's end request left standing behind SR's mask while a 2 KB copy
# starts on the same level, then let in: the wait for the level returns at the long copy's end and its callback runs
# once, after it (#851). dma_stale_old, the control: the level handlers as they were at da3bd122
# (old_scu_dma_stale.c), which take the short copy's end as the long one's.
saturn_add_disc(dma_stale
	SOURCES stale.c
	IP_TITLE "SATURN-FULLSET DMA LIST"
)
saturn_add_disc(dma_stale_old
	SOURCES stale.c old_scu_dma_stale.c
	IP_TITLE "SATURN-FULLSET DMA LIST"
)
target_compile_definitions(dma_stale_old PRIVATE DMA_STALE_OLD)
# The console's pair (#863): the same two discs with the lines on the screen at the end, not on the debug port.
saturn_add_disc(dma_stale_screen
	SOURCES stale.c
	IP_TITLE "SATURN-FULLSET DMA STALE"
)
target_compile_definitions(dma_stale_screen PRIVATE DMA_LIST_SCREEN)
saturn_add_disc(dma_stale_old_screen
	SOURCES stale.c old_scu_dma_stale.c
	IP_TITLE "SATURN-FULLSET DMA STALE OLD"
)
target_compile_definitions(dma_stale_old_screen PRIVATE DMA_STALE_OLD DMA_LIST_SCREEN)

# The old_*.c files and gst_held.c include the library's sources, which include its internal headers (cmake/libjanus.cmake's folders)
set(_janus "${SATURN_SDK}/janus")
foreach(_target dma_callers_old dma_text_old dma_level_old dma_level_held dma_level_unmasked dma_race dma_race_old dma_race_free
		dma_stale_old dma_stale_old_screen)
	target_include_directories(${_target} PRIVATE "${_janus}" "${_janus}/libjanus" "${_janus}/libjanus/kernel"
		"${_janus}/libjanus/kernel/dbgio" "${_janus}/libjanus/scu" "${_janus}/libjanus/scu/bus/b/vdp"
		"${_janus}/liblayer2d")
endforeach()
