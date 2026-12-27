# Name:         CMakeLists.txt
# Description:  The program of tests/netlink.py (cheviman/saturn-chevoz#355, #47): libnet's NetLink modem calls a server on
#               the PC, brings PPP up and exchanges bytes with it over TCP.
# Version:      0.1.0
# Created:      27-12-2026
# Modified:     27-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(netlink_guest
	SOURCES main.c
	LIBRARIES net
	IP_TITLE "SATURN-FULLSET NETLINK"
)
