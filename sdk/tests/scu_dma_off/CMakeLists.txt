# Name:         CMakeLists.txt
# Description:  The SCU DMA destination off a long word disc (#830): 1 to 8 bytes from VDP2 VRAM to work RAM-H with
#               the write address adding 2 bytes, onto a long word (#785's console answers, the controls) and 1 to 3
#               bytes past one, each slot's bytes shown beside whether they are the native emulator's, for a console
#               photo.
#               0.2.0 (cheviman/saturn-chevoz#278): the levels, sizes, sources, adds and update bit left open.
# Version:      0.2.0
# Created:      16-12-2026
# Modified:     26-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(scu_dma_off
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET SCU DMA OFF"
)
