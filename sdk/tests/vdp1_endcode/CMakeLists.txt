# Name:         CMakeLists.txt
# Description:  The console probe of #283: sprites in 16, 64, 128 and 256 colours whose one row holds an end code
#               candidate twice, with ECD 0 and 1 and with horizontal inversion, drawn once by the VDP1 and read back
#               from its frame buffer; the disc prints where each line stopped. Build the disc with the target
#               vdp1_endcode_disc.
# Version:      0.1.0
# Created:      04-12-2026
# Modified:     04-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(vdp1_endcode
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET VDP1 ENDCODE"
)
