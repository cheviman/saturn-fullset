# Name:         CMakeLists.txt
# Description:  The SCU interrupt entries' test (#424, #425): scu_mac sums with MAC.L while SCU timer 0's handler and
#               then the A-Bus's external interrupt 0's multiply, through scu_ic_ihr_set(), and must have no wrong
#               sum; scu_mac_control sets the handlers with the BIOS's call alone and must have some in each.
#               scu_mac_refuse_set and scu_mac_refuse_get ask for a vector the calls don't accept and must stop.
#               scu_mac_ist_control reads external interrupt 00's IST bit by libyaul's numbering and must fail
#               (#434). sdk/tests/scu_mac/scu_mac.py runs any of them.
# Version:      0.3.0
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

saturn_add_disc(scu_mac_ist_control
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET SCU IST CONTROL"
)
target_compile_definitions(scu_mac_ist_control PRIVATE SCU_MAC_IST_CONTROL)

saturn_add_disc(scu_mac_refuse_set
	SOURCES refuse.c
	IP_TITLE "SATURN-FULLSET SCU REFUSE SET"
)

saturn_add_disc(scu_mac_refuse_get
	SOURCES refuse.c
	IP_TITLE "SATURN-FULLSET SCU REFUSE GET"
)
target_compile_definitions(scu_mac_refuse_get PRIVATE SCU_MAC_REFUSE_GET)
