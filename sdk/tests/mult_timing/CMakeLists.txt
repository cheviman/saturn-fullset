# Name:         CMakeLists.txt
# Description:  The multiplier's timing disc (#954): MAC.L and DMULS.L with 0 to 3 other instructions after them, for a
#               console, and for sdk/tests/mult_timing.py on the native.
# Version:      0.1.0
# Created:      24-12-2026
# Modified:     24-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(mult_timing
	SOURCES main.c loops.sx
	IP_TITLE "JANUS MULTIPLIER TIMING"
)
