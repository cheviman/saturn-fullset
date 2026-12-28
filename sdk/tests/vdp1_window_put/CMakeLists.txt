# Name:         CMakeLists.txt
# Description:  The window put disc (#1131): a list put and rendered between the V-blank-in that ends the synced list
#               and the VBLANK-OUT that ends its sync, in the automatic, fixed and variable intervals. Shown on the
#               screen for a console and left in VDP2 VRAM for sdk/tests/vdp1_window_put.py.
# Version:      0.1.0
# Created:      28-12-2026
# Modified:     28-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(vdp1_window_put
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET VDP1 WINDOW PUT"
)
