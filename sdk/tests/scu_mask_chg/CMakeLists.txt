# Name:         CMakeLists.txt
# Description:  The BIOS mask change disc (#780): what timer 0's IST bit reads after scu_ic_mask_chg with SR's mask
#               at 15, while the bit is pending, and whether the interrupt is taken once the mask opens, with the
#               direct IMS write as the control (scu_ist's console answer), shown on the screen for a console photo.
#               0.2.0 (#822): dir and bkeep also without the write of 1s to IST, and the handler's first IST read.
# Version:      0.2.0
# Created:      14-12-2026
# Modified:     16-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(scu_mask_chg
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET SCU MASK CHG"
)
