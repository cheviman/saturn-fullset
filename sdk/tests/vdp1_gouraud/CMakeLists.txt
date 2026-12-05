# Name:         CMakeLists.txt
# Description:  The VDP1 Gouraud disc (#285): lines, polygons and distorted sprites with a different Gouraud entry at
#               each vertex, drawn once and read back from the frame buffer, shown on the screen for a console photo.
# Version:      0.1.0
# Created:      04-12-2026
# Modified:     04-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(vdp1_gouraud
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET VDP1 GOURAUD"
)
