# Name:         CMakeLists.txt
# Description:  The program tests/pc_link_disc.py sends to the PC link sample to run (#1076): it writes a block the PC reads
#               back, and opens a server of its own at the rate and in the way the PC asked for.
# Version:      0.1.0
# Created:      27-12-2026
# Modified:     27-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(pc_link_guest
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET PC LINK GUEST"
)
