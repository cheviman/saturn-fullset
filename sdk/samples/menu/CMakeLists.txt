# Name:         CMakeLists.txt
# Description:  The libmenu sample (#738): a menu of three colours driven by the pad; the frame check presses Down
#               and A, and the same disc with no input is its control.
# Version:      0.1.0
# Created:      13-12-2026
# Modified:     13-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(menu
	SOURCES main.c
	LIBRARIES menu
	IP_TITLE "SATURN-FULLSET MENU"
)
