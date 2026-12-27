# Name:         CMakeLists.txt
# Description:  The first sample: two lines of text over a blue back screen, built into a bootable disc.
# Version:      0.1.1
# Created:      17-11-2026
# Modified:     27-12-2026 (0.1.1: layer2d, for the screens every game needs, #1095), 17-11-2026
# Author:       Sebastian Toyos

saturn_add_disc(hello
	SOURCES main.c
	LIBRARIES layer2d
	IP_TITLE "SATURN-FULLSET HELLO"
)
