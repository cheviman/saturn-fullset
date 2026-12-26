# Name:         CMakeLists.txt
# Description:  The external screen disc (#1061), for a console with a board in the cartridge slot that ties EXBG0-23
#               high or low: the VDP2 takes that colour in NBG1's place, or doesn't. Five steps on the pad, each said on
#               the screen; sdk/tests/external_screen.py checks the registers of each on an emulator, which has no
#               external screen to show.
# Version:      0.1.0
# Created:      26-12-2026
# Modified:     26-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(external_screen
	SOURCES main.c
	LIBRARIES layer2d
	IP_TITLE "SATURN-FULLSET EXTERNAL SCREEN"
)
