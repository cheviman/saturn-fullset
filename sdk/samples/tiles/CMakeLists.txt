# Name:         CMakeLists.txt
# Description:  The tiles sample (#129): a picture cut into a 16-colour tile set of 8x8 cells and its map on
#               NBG0, another into a 256-colour set of 16x16 tiles on NBG1, both with repeated and flipped
#               cells, and a sprite sheet cut into three VDP1 characters drawn side by side. Its frame is
#               checked against expected.json, which make_expected.py writes from the PNGs themselves.
# Version:      0.1.0
# Created:      21-11-2026
# Modified:     21-11-2026
# Author:       Sebastian Toyos

saturn_add_disc(tiles
	SOURCES main.c
	LIBRARIES layer2d
	IP_TITLE "SATURN-FULLSET TILES"
)
saturn_add_asset(tiles plane.png FORMAT tile4)
saturn_add_asset(tiles big.png FORMAT tile8 CELL 16)
saturn_add_asset(tiles sheet.png FORMAT sprite4 FRAME 12x10)
