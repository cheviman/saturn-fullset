# Name:         CMakeLists.txt
# Description:  The V-Blank-OUT interrupt disc (cheviman/saturn-chevoz#297): where in the blank's last line the
#               interrupt comes, against TVSTAT's and VCNT's edges, and up to when after it a write of FBCR's FCM and FCT
#               is that blank's frame buffer change. Shown on the screen for a console.
# Version:      0.1.0
# Created:      18-12-2026
# Modified:     18-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(vdp1_change_irq
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET VDP1 CHANGE IRQ"
)
