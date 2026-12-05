# Name:         CMakeLists.txt
# Description:  The console probe of #419: squares drawn as polylines with one corner outside -1024..1023 (bits
#               15-11 not the copies of bit 10 ST-013-R3 6.7, p. 105 asks for), so a photo of the TV says how many
#               bits of a vertex the VDP1 takes. It checks nothing: row 0 and column "ctl" are its controls on the
#               screen. Build the disc with the target vdp1_vertex_disc.
# Version:      0.1.0
# Created:      04-12-2026
# Modified:     04-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(vdp1_vertex
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET VDP1 VERTEX"
)
