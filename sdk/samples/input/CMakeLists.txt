# Name:         CMakeLists.txt
# Description:  The input sample (#36): draws a panel for each device Janus's input layer reads, on both
#               ports and through a 6P multitap, the Stunner included. Its frame is checked once per case,
#               each with the input the native emulator injects (input-<case>.json) and the cells the
#               sample must draw (expected-<case>.json), both written by make_expected.py.
# Version:      0.2.0
# Created:      18-11-2026
# Modified:     25-11-2026
# Author:       Sebastian Toyos

saturn_add_disc(input
	SOURCES main.c
	LIBRARIES layer2d
	IP_TITLE "SATURN-FULLSET INPUT"
)
