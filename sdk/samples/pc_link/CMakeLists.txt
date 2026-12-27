# Name:         CMakeLists.txt
# Description:  The PC link sample (#1076): a program that only waits for a PC on the serial line, which reads and writes the
#               console's memory and runs programs (pc_link.h, docs/pc-link.md).
# Version:      0.1.0
# Created:      27-12-2026
# Modified:     27-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(pc_link
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET PC LINK"
)
