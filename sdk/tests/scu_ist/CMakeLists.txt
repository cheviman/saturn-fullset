# Name:         CMakeLists.txt
# Description:  The SCU interrupt status disc (#284): what IST reads after the SH-2 takes an SCU interrupt, after a
#               masked source fires, and whether a rise is lost while IST is written (the bulletin's item 07), with
#               Table 3.8's write 0 / write 1 as the control, shown on the screen for a console photo.
# Version:      0.1.0
# Created:      04-12-2026
# Modified:     04-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(scu_ist
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET SCU IST"
)
