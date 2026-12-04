# Name:         CMakeLists.txt
# Description:  The INTBACK in the display disc (#426): an INTBACK for the peripherals alone issued at known lines,
#               in the display and in V-BLANK (the control), timed on the master's FRT to SF's fall and the SMPC's
#               interrupt, and shown on the screen for a console.
# Version:      0.1.0
# Created:      04-12-2026
# Modified:     04-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(intback_display
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET INTBACK DISPLAY"
)
