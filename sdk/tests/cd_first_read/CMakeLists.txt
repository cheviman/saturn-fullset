# Name:         CMakeLists.txt
# Description:  The discs whose first look at the disc comes right after the CD block's start (#1111, cd_first_read.py):
#               a sector read after cd_block_init(), and an overlay loaded with no cd_block_init() before.
# Version:      0.1.0
# Created:      28-12-2026
# Modified:     28-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(cd_first_read
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET FIRST READ"
)

saturn_add_overlay(cd_first_read_overlay FIRST SOURCES first.c)
saturn_add_disc(cd_first_read_overlay
	SOURCES main.c
	OVERLAY_REGION LOW 0x1000
	IP_TITLE "SATURN-FULLSET FIRST OVERLAY"
)
target_compile_definitions(cd_first_read_overlay PRIVATE CD_FIRST_READ_OVERLAY)
