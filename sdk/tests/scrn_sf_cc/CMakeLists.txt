# Name:         CMakeLists.txt
# Description:  scrn_sf_cc: the four special colour calculation modes in one picture (#1139), NBG k in mode k. scrn_sf_cc.py
#               checks the register and the picture. scrn_sf_cc_control never calls vdp2_scrn_sf_cc_mode_set: its picture
#               must be wrong in the three modes that aren't the register's 0.
# Version:      0.1.0
# Created:      28-12-2026
# Modified:     28-12-2026
# Author:       Sebastian Toyos

foreach(_disc IN ITEMS scrn_sf_cc scrn_sf_cc_control)
	saturn_add_disc(${_disc}
		SOURCES main.c
		LIBRARIES layer2d
		IP_TITLE "SATURN-FULLSET SFCCMD"
	)
endforeach()
target_compile_definitions(scrn_sf_cc_control PRIVATE SCRN_SF_CC_CONTROL=1)
