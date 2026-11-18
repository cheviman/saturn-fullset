# Name:         CMakeLists.txt
# Description:  The timing sample (#37): one disc that tells PAL from NTSC by asking Janus for the refresh
#               rate and measuring it. The default IP_AREAS (JTUBKAEL) lets every region's BIOS boot it,
#               so the same disc is checked with the American and the European BIOS.
# Version:      0.1.0
# Created:      18-11-2026
# Modified:     18-11-2026
# Author:       Sebastian Toyos

saturn_add_disc(timing
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET TIMING"
)
