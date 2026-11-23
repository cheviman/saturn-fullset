# Name:         CMakeLists.txt
# Description:  The palette sample (#83): a 16-colour and a 256-colour PNG, converted by the build with
#               satasset (pal4, pal8), shown as VDP2 cells with their palettes in colour RAM. Its frame is
#               checked against expected.json, which make_expected.py writes from the PNGs themselves.
# Version:      0.1.0
# Created:      21-11-2026
# Modified:     21-11-2026
# Author:       Sebastian Toyos

saturn_add_disc(palette
	SOURCES main.c
	LIBRARIES layer2d
	IP_TITLE "SATURN-FULLSET PALETTE"
)
saturn_add_asset(palette cells16.png FORMAT pal4)
saturn_add_asset(palette cells256.png FORMAT pal8)
