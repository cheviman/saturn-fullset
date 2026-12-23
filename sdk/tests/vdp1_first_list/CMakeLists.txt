# Name:         CMakeLists.txt
# Description:  The first list disc (#983, #989): a list started as soon as the variable or fixed mode is set, and
#               whether its draw ends.
#               Shown on the screen for a console and left in VDP2 VRAM for sdk/tests/vdp1_first_list.py.
# Version:      0.2.0
# Created:      23-12-2026
# Modified:     23-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(vdp1_first_list
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET VDP1 FIRST LIST"
)
