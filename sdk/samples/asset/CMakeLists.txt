# Name:         CMakeLists.txt
# Description:  The asset sample (#33): picture.png, converted by the build with satasset, shown as a VDP2
#               bitmap. Its frame is checked against expected.json, which make_expected.py writes from the
#               PNG itself.
# Version:      0.1.0
# Created:      18-11-2026
# Modified:     18-11-2026
# Author:       Sebastian Toyos

saturn_add_disc(asset
	SOURCES main.c
	LIBRARIES layer2d
	IP_TITLE "SATURN-FULLSET ASSET"
)
saturn_add_asset(asset picture.png FORMAT rgb555)
