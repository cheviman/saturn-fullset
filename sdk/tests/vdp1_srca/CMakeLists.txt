# Name:         CMakeLists.txt
# Description:  The console probe of #352: a character drawn with CMDSRCA at its address / 8 plus 0, 1, 2, 3, 4 and
#               8, so a photo of the TV says what the VDP1 does with the two low bits ST-013-R3 6.5, p. 103 fixes at
#               00B. It checks nothing: the offsets 0, 4 and 8 are its controls on the screen. Build the disc with
#               the target vdp1_srca_disc.
# Version:      0.1.0
# Created:      03-12-2026
# Modified:     03-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(vdp1_srca
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET VDP1 SRCA"
)
