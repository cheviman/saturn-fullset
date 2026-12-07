# Name:         CMakeLists.txt
# Description:  The PCM end's DMA disc (#520, #399): SGL's PCM copy pattern in Janus code, a 16384-byte sound whose
#               last piece is 2 bytes; the back screen goes green when the program goes on past it. On the native
#               before #520 it stops in the last piece's wait and stays blue: that build is the control.
# Version:      0.1.0
# Created:      07-12-2026
# Modified:     07-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(pcm_dma_end
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET PCM DMA END"
)
