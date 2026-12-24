# Name:         CMakeLists.txt
# Description:  The high-speed shrink test (#706): draw_list_hss draws scene.h's characters at each of their widths
#               through liblayer2d's draw_list, and draw_list_hss.py checks every dot of its frame against the VDP1
#               manual's Figure 6.5. The control disc is the same program with the bit left off.
# Version:      0.1.0
# Created:      24-12-2026
# Modified:     24-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(draw_list_hss
	SOURCES main.c
	LIBRARIES layer2d
	IP_TITLE "SATURN-FULLSET DRAW LIST HSS"
)

saturn_add_disc(draw_list_hss_control
	SOURCES main.c
	LIBRARIES layer2d
	IP_TITLE "SATURN-FULLSET DRAW LIST HSS CONTROL"
)
target_compile_definitions(draw_list_hss_control PRIVATE DRAW_LIST_HSS_CONTROL=1)
