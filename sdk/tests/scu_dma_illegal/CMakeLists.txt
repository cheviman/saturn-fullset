# Name:         CMakeLists.txt
# Description:  The SCU DMA-illegal disc (#286): the transfers Sega's SCU bulletin prohibits (items 01, 02, 04, 16),
#               and a transfer on one bus, direct and indirect, each with the end and DMA-illegal interrupts it raised,
#               IST and what its destination holds, behind legal controls across buses. Shown on the screen for a
#               console; the pad chooses which risky case runs first. The back colour, written by the CPU, says
#               where a case that never comes back stands.
# Version:      0.3.0
# Created:      04-12-2026
# Modified:     06-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(scu_dma_illegal
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET SCU DMA ILLEGAL"
)
