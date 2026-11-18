# Name:         CMakeLists.txt
# Description:  The first sample: a red rectangle over a blue back screen, built into a bootable disc.
# Version:      0.1.0
# Created:      17-11-2026
# Modified:     17-11-2026
# Author:       Sebastian Toyos

saturn_add_disc(hello
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET HELLO"
)
