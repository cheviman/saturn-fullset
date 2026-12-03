# Name:         CMakeLists.txt
# Description:  The SCU interrupt entries' test (#424): scu_mac sums with MAC.L while SCU timer 0's handler
#               multiplies, through scu_ic_ihr_set(), and must have no wrong sum; scu_mac_control sets the handler
#               with the BIOS's call alone and must have some. sdk/tests/scu_mac/scu_mac.py runs either.
# Version:      0.1.0
# Created:      03-12-2026
# Modified:     03-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(scu_mac
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET SCU MAC"
)

saturn_add_disc(scu_mac_control
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET SCU MAC CONTROL"
)
target_compile_definitions(scu_mac_control PRIVATE SCU_MAC_CONTROL)
