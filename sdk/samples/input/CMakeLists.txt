# Name:         CMakeLists.txt
# Description:  The input sample (#36): draws what Janus's input layer reads from port 1. Its frame is
#               checked once per device the emulators emulate, each with the input the emulator injects
#               (input-<case>.json) and the cells the sample must draw (expected-<case>.json), both written
#               by make_expected.py.
# Version:      0.1.0
# Created:      18-11-2026
# Modified:     22-11-2026
# Author:       Sebastian Toyos

saturn_add_disc(input
	SOURCES main.c
	LIBRARIES layer2d
	IP_TITLE "SATURN-FULLSET INPUT"
)
