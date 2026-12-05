# Name:         CMakeLists.txt
# Description:  The INTBACK session disc (#281): an INTBACK with the status and the peripherals, followed through
#               its peripheral phase (continue, break, a continue late or in the display) and timed on the master's
#               FRT, for a console run through SAROO.
# Version:      0.1.0
# Created:      04-12-2026
# Modified:     04-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(intback_session
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET INTBACK SESSION"
)
