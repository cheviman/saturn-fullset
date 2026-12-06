# Name:         CMakeLists.txt
# Description:  The clock change disc (#421): VRAM, colour RAM, the frame buffers and the VDP1's write-only
#               registers after the master's own CKCHG352, and what NMIREQ and MSHON give the master, shown on the
#               screen for a console and left in VDP2 VRAM for sdk/tests/clock_change.py. The control does all of
#               it but the CKCHG: every memory must read as kept.
# Version:      0.1.0
# Created:      04-12-2026
# Modified:     04-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(clock_change
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET CLOCK CHANGE"
)

saturn_add_disc(clock_change_control
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET CLOCK CHANGE CONTROL"
)
target_compile_definitions(clock_change_control PRIVATE CC_CONTROL=1)
