# Name:         CMakeLists.txt
# Description:  The libtga sample: a TGA image decoded on the Saturn and shown as a VDP2 bitmap, built
#               with one of Janus's optional libraries.
# Version:      0.1.0
# Created:      18-11-2026
# Modified:     18-11-2026
# Author:       Sebastian Toyos

saturn_add_disc(tga
	SOURCES main.c
	LIBRARIES tga layer2d
	IP_TITLE "SATURN-FULLSET TGA"
)
