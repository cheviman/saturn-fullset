# Name:         CMakeLists.txt
# Description:  The SCU DMA-illegal disc (#286): the transfers Sega's SCU bulletin prohibits (items 01, 02, 04, 16),
#               direct and indirect, each with the end and DMA-illegal interrupts it raised, IST, the level's address
#               registers and what its destination holds, behind three legal controls. Shown on the screen for a
#               console.
# Version:      0.1.0
# Created:      04-12-2026
# Modified:     04-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(scu_dma_illegal
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET SCU DMA ILLEGAL"
)
