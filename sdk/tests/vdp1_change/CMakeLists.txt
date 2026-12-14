# Name:         CMakeLists.txt
# Description:  The VDP1 change disc (#554, #604, #593): FBCR = FCM|FCT written at points in the display and through
#               the V blank, and the time the frame buffer change comes, by EDSR's CEF and by a mark in the frame
#               buffer being drawn. Shown on the screen for a console and left in VDP2 VRAM for
#               sdk/tests/vdp1_change.py. The control's trials never write FBCR: no change may come.
# Version:      0.1.0
# Created:      10-12-2026
# Modified:     10-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(vdp1_change
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET VDP1 CHANGE"
)

saturn_add_disc(vdp1_change_no_write
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET VDP1 CHANGE NO WRITE"
)
target_compile_definitions(vdp1_change_no_write PRIVATE VC_CONTROL_NO_WRITE=1)
