# Name:         CMakeLists.txt
# Description:  The libmenu sample (#738): a menu of three colours driven by the pad; the frame check presses Down
#               and A, and its controls are the same disc with no input and the disc whose menu lacks
#               MENU_INPUT_ENABLED (#768).
# Version:      0.2.0
# Created:      13-12-2026
# Modified:     29-12-2026 (0.2.0: menu_rows, the menu drawn by the program, #1166), 14-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(menu
	SOURCES main.c
	LIBRARIES menu
	IP_TITLE "SATURN-FULLSET MENU"
)

saturn_add_disc(menu_control
	SOURCES main.c
	LIBRARIES menu
	IP_TITLE "SATURN-FULLSET MENU CONTROL"
)
target_compile_definitions(menu_control PRIVATE MENU_CONTROL=1)

# The menu drawn by the program (#1166), in the letters of the text test's font.
foreach(name menu_rows menu_rows_control)
	saturn_add_disc(${name}
		SOURCES rows.c
		LIBRARIES menu layer2d
		IP_TITLE "SATURN-FULLSET MENU ROWS"
	)
	saturn_add_asset(${name} ../../tests/text/font.png FORMAT font CHARS ../../tests/text/font.txt GLYPH 8x16
		NAME letters)
endforeach()
target_compile_definitions(menu_rows_control PRIVATE MENU_CONTROL=1)
