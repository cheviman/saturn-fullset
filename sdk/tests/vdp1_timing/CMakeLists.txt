# Name:         CMakeLists.txt
# Description:  The VDP1 timing disc (#428): lists of known commands timed from the PTMR write to the draw end on
#               the master's FRT, shown on the screen for a console and left in VDP2 VRAM for
#               sdk/tests/vdp1_timing.py. The control's lists have no draw end command: every run must time out.
#               The second disc (#524) times what the first didn't draw, with its own control.
#               The third (saturn-chevoz#226, #296): shrunk sprites, short lines and perf_meter's lists.
# Version:      0.3.0
# Created:      03-12-2026
# Modified:     26-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(vdp1_timing
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET VDP1 TIMING"
)

saturn_add_disc(vdp1_timing_no_end
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET VDP1 TIMING NO END"
)
target_compile_definitions(vdp1_timing_no_end PRIVATE VT_CONTROL_NO_END=1)

saturn_add_disc(vdp1_timing_parts
	SOURCES main.c parts.c
	IP_TITLE "SATURN-FULLSET VDP1 TIMING PARTS"
)
target_compile_definitions(vdp1_timing_parts PRIVATE VT_PARTS=1)

saturn_add_disc(vdp1_timing_parts_no_end
	SOURCES main.c parts.c
	IP_TITLE "SATURN-FULLSET VDP1 PARTS NO END"
)
target_compile_definitions(vdp1_timing_parts_no_end PRIVATE VT_PARTS=1 VT_CONTROL_NO_END=1)

saturn_add_disc(vdp1_timing_shrink
	SOURCES main.c parts.c
	IP_TITLE "SATURN-FULLSET VDP1 SHRINK"
)
target_compile_definitions(vdp1_timing_shrink PRIVATE VT_PARTS=2)
