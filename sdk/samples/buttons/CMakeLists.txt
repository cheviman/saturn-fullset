# Name:         CMakeLists.txt
# Description:  The buttons sample (#1191): the Saturn's pad with what is held lit on it, and the 33 pictures of a button,
#               the stick, the mouse and the pad, in the outline style and in white while held. Its frame is checked
#               with nothing held and with buttons held.
# Version:      0.1.0
# Created:      29-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(buttons
	SOURCES main.c
	LIBRARIES game2d
	IP_TITLE "SATURN-FULLSET BUTTONS"
)
saturn_add_button_art(buttons STYLES fill outline SIZE 16 PAD)
