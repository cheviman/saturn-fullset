# Name:         CMakeLists.txt
# Description:  The Japanese text sample (#696): ja.po's pages, 645 different characters, in a font of 16x16 glyphs (8x16
#               the half-width ones) that holds just the characters the pages use, drawn by libgame2d from a cache of 240
#               of them in VDP1 VRAM (loadFontCache), each page broken into lines by the Japanese rules. japanese.py checks every frame of every
#               page against the picture it draws from the font file and ja.po.
#               japanese_sjis is the same program from sjis/ja.po, the same file in Shift-JIS: its disc is japanese's
#               byte for byte. japanese_small has a cache of 64 glyphs, fewer than the fifth page needs: the four before
#               it are drawn, and it stops the program on drawTextFont's assert. japanese_moved is the control: fonts/codes_moved.bdf, one dot of one glyph
#               moved.
#               japanese_plane is plane.c, the same pages on a scroll screen, its VDP2 VRAM with room for 240 glyphs
#               (text_plane.h, #1008). japanese_plane_all has room for the whole font, so its frames are the ones the
#               others must have; japanese_plane_small has room for 60, and a page over it isn't shown;
#               japanese_plane_moved is the control.
# Version:      0.3.0
# Created:      24-12-2026
# Modified:     24-12-2026 (0.2.0: on libgame2d, #1009; 0.3.0: the pages on a scroll screen, #1008)
# Author:       Sebastian Toyos

# The font, a BDF or TTF file with the pages' characters at 16 dots. fonts/codes.bdf, the repository's, isn't a
# typeface: it draws each character as its code point in hexadecimal, as no Japanese font that is CC0 is at hand
# (ASSETS.md). make_font.py --hex makes a BDF from GNU Unifont's .hex file.
set(JAPANESE_FONT "${CMAKE_CURRENT_SOURCE_DIR}/fonts/codes.bdf" CACHE FILEPATH "The font of the japanese sample (BDF or TTF)")
set(JAPANESE_FONT_OPTIONS "" CACHE STRING "saturn_add_asset's words for JAPANESE_FONT (a TTF's SIZE 16)")

set(JAPANESE_CACHE 240)
set(JAPANESE_CACHE_SMALL 64)
# Glyphs in VDP2 VRAM: enough for every character of ja.po, and too few for most pages.
set(JAPANESE_PLANE_ALL 660)
set(JAPANESE_PLANE_SMALL 60)

saturn_string_characters(ja_characters ja.po)
saturn_string_characters(sjis_characters sjis/ja.po)

function(japanese_disc source library name characters po cache font)
	saturn_add_disc(${name}
		SOURCES ${source}
		LIBRARIES ${library}
		IP_TITLE "SATURN-FULLSET JAPANESE"
	)
	saturn_add_asset(${name} "${font}" FORMAT font CHARS "${characters}" GLYPH 16x16 WIDTHS CACHE ${cache} NAME kanji
		${JAPANESE_FONT_OPTIONS})
	saturn_add_asset(${name} ${po} FORMAT strings CHARS "${characters}" ${ARGN} NAME pages)
endfunction()

# The strings' CACHE refuses at the build a page the cache can't hold; japanese_small does without it on purpose.
japanese_disc(main.c game2d japanese "${ja_characters}" ja.po ${JAPANESE_CACHE} "${JAPANESE_FONT}" CACHE ${JAPANESE_CACHE})
japanese_disc(main.c game2d japanese_sjis "${sjis_characters}" sjis/ja.po ${JAPANESE_CACHE} "${JAPANESE_FONT}" CACHE ${JAPANESE_CACHE})
japanese_disc(main.c game2d japanese_small "${ja_characters}" ja.po ${JAPANESE_CACHE_SMALL} "${JAPANESE_FONT}")
japanese_disc(main.c game2d japanese_moved "${ja_characters}" ja.po ${JAPANESE_CACHE} fonts/codes_moved.bdf CACHE ${JAPANESE_CACHE})

japanese_disc(plane.c layer2d japanese_plane "${ja_characters}" ja.po ${JAPANESE_CACHE} "${JAPANESE_FONT}"
	CACHE ${JAPANESE_CACHE})
japanese_disc(plane.c layer2d japanese_plane_all "${ja_characters}" ja.po ${JAPANESE_PLANE_ALL} "${JAPANESE_FONT}")
japanese_disc(plane.c layer2d japanese_plane_small "${ja_characters}" ja.po ${JAPANESE_PLANE_SMALL} "${JAPANESE_FONT}")
japanese_disc(plane.c layer2d japanese_plane_moved "${ja_characters}" ja.po ${JAPANESE_CACHE} fonts/codes_moved.bdf)
