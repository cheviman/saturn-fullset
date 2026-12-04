# Name:         CMakeLists.txt
# Description:  The A-Bus interrupt acknowledge disc (#288): AIACK as the BIOS leaves it, its read and write, and how
#               many of four CD block command ends (CMOK, external interrupt 00) the SH-2 takes when the handler
#               writes 1 to AIACK, when it doesn't, and when AIACK starts at 0. Shown on the screen for a console.
# Version:      0.1.0
# Created:      04-12-2026
# Modified:     04-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(scu_aiack
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET SCU AIACK"
)
