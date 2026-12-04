# Name:         CMakeLists.txt
# Description:  The console probe of #282: polygons in colour mode 000 with CMDCOLR 8000H, FC00H and 0000H, MSB-on
#               polygons over a colour bank fill, and an RGB sprite with words without the MSB, SPD 0 and 1, read
#               back from the frame buffer and shown on the screen. Its controls are on the same screen. Build the
#               disc with the target vdp1_transp_disc.
# Version:      0.1.0
# Created:      04-12-2026
# Modified:     04-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(vdp1_transp
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET VDP1 TRANSP"
)
