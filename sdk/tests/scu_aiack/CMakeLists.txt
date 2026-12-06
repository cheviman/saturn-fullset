# Name:         CMakeLists.txt
# Description:  The A-Bus interrupt acknowledge disc (#288): AIACK as it was left, then written with the CD block's
#               request (CMOK, external interrupt 00) off, the control, and read after the request is put on with
#               IMS's A-Bus bit masked, open, and the SH-2 open. Shown on the screen for a console.
# Version:      0.2.0
# Created:      04-12-2026
# Modified:     06-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(scu_aiack
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET SCU AIACK"
)
