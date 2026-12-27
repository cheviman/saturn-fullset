# Name:         CMakeLists.txt
# Description:  The program of tests/net_disc.py (#47): libnet on the Saturn over its loopback, what its calls cost, and two
#               machines joined by their SCIs.
# Version:      0.1.0
# Created:      27-12-2026
# Modified:     27-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(net_guest
	SOURCES main.c
	LIBRARIES net
	IP_TITLE "SATURN-FULLSET NET GUEST"
)

# The control of net_disc.py --rate-apart: another rate than the other machine's.
saturn_add_disc(net_guest_apart
	SOURCES main.c
	LIBRARIES net
	IP_TITLE "SATURN-FULLSET NET APART"
)
target_compile_definitions(net_guest_apart PRIVATE GUEST_RATE=56000)
