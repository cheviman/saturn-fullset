# Name:         CMakeLists.txt
# Description:  The VDP1 timing disc (#428): lists of known commands timed from the PTMR write to the draw end on
#               the master's FRT, shown on the screen for a console and left in VDP2 VRAM for
#               sdk/tests/vdp1_timing.py. The control's lists have no draw end command: every run must time out.
# Version:      0.1.0
# Created:      03-12-2026
# Modified:     03-12-2026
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
