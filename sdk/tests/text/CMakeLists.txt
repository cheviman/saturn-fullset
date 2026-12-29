# Name:         CMakeLists.txt
# Description:  The text test (#38): main.c draws the game's strings from en.po or es.po in font.png's 8x16 glyphs,
#               as VDP1 sprites with each glyph's width and as cells of NBG0's map, and text.py checks the frame
#               against the picture it draws from the same sheet, characters file and PO files. text_en and
#               text_es are the two languages; text_moved is the control, font_moved.png (one dot of 'A' moved),
#               which text.py must find in the English frame; text_console takes the language the console's
#               SMEM names (text.py --smem). make_font.py writes the three font files.
#               text_cut compares text_vdp1_draw_cut's commands with text_vdp1_draw's for the glyphs in a box (#379),
#               for cut.py; text_cut_control moves the cut string a dot, and cut.py --control must see every case fail.
#               text_width compares text_width's dots with where text_vdp1_draw puts a glyph after the string (#1150),
#               for width.py; text_width_control takes that glyph a dot right, and every case must fail.
# Version:      0.3.0
# Created:      25-11-2026
# Modified:     29-12-2026 (#1150: text_width); 01-12-2026 (#379: text_cut)
# Author:       Sebastian Toyos

foreach(_disc IN ITEMS en es moved console)
	saturn_add_disc(text_${_disc}
		SOURCES main.c
		LIBRARIES layer2d
		IP_TITLE "SATURN-FULLSET TEXT"
	)
	set(_sheet font.png)
	if(_disc STREQUAL "moved")
		set(_sheet font_moved.png)
	endif()
	saturn_add_asset(text_${_disc} ${_sheet} FORMAT font CHARS font.txt GLYPH 8x16 WIDTHS NAME font)
	saturn_add_asset(text_${_disc} en.po FORMAT strings CHARS font.txt LANGUAGES es.po NAME game_text)
endforeach()
target_compile_definitions(text_es PRIVATE TEXT_LANGUAGE=GAME_TEXT_LANG_ES)
target_compile_definitions(text_console PRIVATE TEXT_LANGUAGE=TEXT_LANGUAGE_CONSOLE)

foreach(_control IN ITEMS "text_cut|" "text_cut_control|CUT_SHIFT_X=1")
	string(REPLACE "|" ";" _pair "${_control}")
	list(GET _pair 0 _disc)
	list(GET _pair 1 _definition)
	saturn_add_disc(${_disc} SOURCES cut.c LIBRARIES layer2d IP_TITLE "SATURN-FULLSET TEXT CUT")
	target_compile_definitions(${_disc} PRIVATE ${_definition})
	saturn_add_asset(${_disc} font.png FORMAT font CHARS font.txt GLYPH 8x16 WIDTHS NAME font)
endforeach()

foreach(_control IN ITEMS "text_width|" "text_width_control|WIDTH_SHIFT=1")
	string(REPLACE "|" ";" _pair "${_control}")
	list(GET _pair 0 _disc)
	list(GET _pair 1 _definition)
	saturn_add_disc(${_disc} SOURCES width.c LIBRARIES layer2d IP_TITLE "SATURN-FULLSET TEXT WIDTH")
	target_compile_definitions(${_disc} PRIVATE ${_definition})
	saturn_add_asset(${_disc} font.png FORMAT font CHARS font.txt GLYPH 8x16 WIDTHS NAME font)
endforeach()
