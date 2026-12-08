# Name:         CMakeLists.txt
# Description:  The turned sprite test (#573): main.c writes the corners liblayer2d's sprite_turn_corners gives
#               over scene.h's grid to VDP1 VRAM and draws scene.h's sprites turned through sprite_turn_add;
#               sprite_turn.py checks both against the exact rotation of sprite_turn.h's rounding. The two control
#               discs must fail it: sprite_turn_apart rounds each product on its own, sprite_turn_moved draws each
#               sprite a dot right of its turn. The three option discs turn grid and sprites with one of
#               sprite_turn_fine.h's choices each (#577): sprite_turn_floor, sprite_turn_exclusive, sprite_turn_half.
# Version:      0.2.0
# Created:      08-12-2026
# Modified:     08-12-2026 (0.2.0: the option discs, #577)
# Author:       Sebastian Toyos

saturn_add_disc(sprite_turn
	SOURCES main.c
	LIBRARIES layer2d
	IP_TITLE "SATURN-FULLSET SPRITE TURN"
)

foreach(_control IN ITEMS "apart=1" "moved=2")
	string(REPLACE "=" ";" _pair "${_control}")
	list(GET _pair 0 _control_name)
	list(GET _pair 1 _control_value)
	saturn_add_disc(sprite_turn_${_control_name}
		SOURCES main.c
		LIBRARIES layer2d
		IP_TITLE "SATURN-FULLSET SPRITE TURN CONTROL"
	)
	target_compile_definitions(sprite_turn_${_control_name} PRIVATE SPRITE_TURN_CONTROL=${_control_value})
endforeach()

foreach(_option IN ITEMS "floor=1" "exclusive=2" "half=3")
	string(REPLACE "=" ";" _pair "${_option}")
	list(GET _pair 0 _option_name)
	list(GET _pair 1 _option_value)
	saturn_add_disc(sprite_turn_${_option_name}
		SOURCES main.c
		LIBRARIES layer2d
		IP_TITLE "SATURN-FULLSET SPRITE TURN OPTION"
	)
	target_compile_definitions(sprite_turn_${_option_name} PRIVATE SPRITE_TURN_OPTION=${_option_value})
endforeach()
