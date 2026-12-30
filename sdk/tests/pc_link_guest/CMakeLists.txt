# Name:         CMakeLists.txt
# Description:  The program tests/pc_link_disc.py sends to the PC link sample to run (#1076): it writes a block the PC reads
#               back, and opens a server of its own at the rate and in the way the PC asked for.
# Version:      0.3.0
# Created:      27-12-2026
# Modified:     29-12-2026 (0.3.0: the padded discs of pc_link_disc.py --rates, #1215; 0.2.0: a second disc that receives by DMA from its start, for tests/pc_link_gdb.py --dma, #1081)
# Author:       Sebastian Toyos

saturn_add_disc(pc_link_guest
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET PC LINK GUEST"
)

saturn_add_disc(pc_link_guest_dma
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET PC LINK GUEST DMA"
)
target_compile_definitions(pc_link_guest_dma PRIVATE GUEST_FLAGS=FLAG_DMA)

# The same program with its code moved: what an interrupt waits for depends on where it falls (#1215).
foreach(padding 256 1024 2048)
	saturn_add_disc(pc_link_guest_pad${padding}
		SOURCES main.c
		IP_TITLE "SATURN-FULLSET PC LINK GUEST PAD"
	)
	target_compile_definitions(pc_link_guest_pad${padding} PRIVATE GUEST_PADDING=${padding})
endforeach()
