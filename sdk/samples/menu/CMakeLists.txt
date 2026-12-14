# Name:         CMakeLists.txt
# Description:  The libmenu sample (#738): a menu of three colours driven by the pad; the frame check presses Down
#               and A, and its controls are the same disc with no input and the disc whose menu lacks
#               MENU_INPUT_ENABLED (#768).
# Version:      0.1.1
# Created:      13-12-2026
# Modified:     14-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(menu
	SOURCES main.c
	LIBRARIES menu
	IP_TITLE "SATURN-FULLSET MENU"
)

saturn_add_disc(menu_control
	SOURCES main.c
	LIBRARIES menu
	IP_TITLE "SATURN-FULLSET MENU CONTROL"
)
target_compile_definitions(menu_control PRIVATE MENU_CONTROL=1)
