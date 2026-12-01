# Name:         CMakeLists.txt
# Description:  The draw_list heap test (#356): the preamble's command tables must have every word set whatever the
#               memory under them held. draw_list_heap and draw_list_heap_filled draw the same polygon through
#               draw_list, the second with the heap block draw_list_init takes filled first; draw_list_heap_own
#               fills its own array and calls vdp1_env_preamble_populate. draw_list_heap.py checks every word of
#               the preamble in VDP1 VRAM and compares the two layer discs' tables and frames. The control sets a
#               jump bit in one table by hand, and the script must fail on that table's CTRL only.
# Version:      0.1.0
# Created:      01-12-2026
# Modified:     01-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(draw_list_heap
	SOURCES main.c
	LIBRARIES layer2d
	IP_TITLE "SATURN-FULLSET DRAW LIST HEAP"
)

saturn_add_disc(draw_list_heap_filled
	SOURCES main.c
	LIBRARIES layer2d
	IP_TITLE "SATURN-FULLSET DRAW LIST HEAP FILLED"
)
target_compile_definitions(draw_list_heap_filled PRIVATE DRAW_LIST_HEAP_FILLED=1)

saturn_add_disc(draw_list_heap_own
	SOURCES main.c
	LIBRARIES layer2d
	IP_TITLE "SATURN-FULLSET DRAW LIST HEAP OWN"
)
target_compile_definitions(draw_list_heap_own PRIVATE DRAW_LIST_HEAP_OWN=1)

saturn_add_disc(draw_list_heap_control
	SOURCES main.c
	LIBRARIES layer2d
	IP_TITLE "SATURN-FULLSET DRAW LIST HEAP CONTROL"
)
target_compile_definitions(draw_list_heap_control PRIVATE DRAW_LIST_HEAP_OWN=1 DRAW_LIST_HEAP_CONTROL=1)
