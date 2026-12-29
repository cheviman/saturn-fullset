# Name:         CMakeLists.txt
# Description:  The buttons sample (#1191): the Saturn's pad with what is held lit on it, and the 34 pictures of a button,
#               the stick, the mouse and the two controllers, in the outline style, and in white while held or plugged
#               in. Its frame is checked with nothing held, with buttons held and with a 3D Control Pad.
# Version:      0.2.0
# Created:      29-12-2026
# Modified:     29-12-2026 (0.2.0: the two controllers, #1216)
# Author:       Sebastian Toyos

saturn_add_disc(buttons
	SOURCES main.c
	LIBRARIES game2d
	IP_TITLE "SATURN-FULLSET BUTTONS"
)
saturn_add_button_art(buttons STYLES fill outline SIZE 16 PAD)
