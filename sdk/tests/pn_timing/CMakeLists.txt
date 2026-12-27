# Name:         CMakeLists.txt
# Description:  #648's probe for the console: pattern name reads in both banks of a VDP2 VRAM pair (A0/B0, A1/B1),
#               which page a same-timing pair's B screen draws, thirteen cases a page each (pn_timing.h), the text
#               in the text test's font as VDP1 sprites. pn_timing.py runs it on an emulator and reads every tag
#               page's block.
# Version:      0.3.0
# Created:      10-12-2026
# Modified:     10-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(pn_timing
	SOURCES main.c
	LIBRARIES layer2d
	IP_TITLE "SATURN-FULLSET PN TIMING"
)
# The text test's font (sdk/tests/text): 8x16 glyphs with their widths.
saturn_add_asset(pn_timing ../text/font.png FORMAT font CHARS ../text/font.txt GLYPH 8x16 WIDTHS NAME font)

# cheviman/saturn-chevoz#259: screens that differ, every cell of a tag page saying what it is (cells.c).
saturn_add_disc(pn_timing_cells
	SOURCES cells.c
	LIBRARIES layer2d
	IP_TITLE "SATURN-FULLSET PN CELLS"
)
saturn_add_asset(pn_timing_cells ../text/font.png FORMAT font CHARS ../text/font.txt GLYPH 8x16 WIDTHS NAME font)
