# Name:         CMakeLists.txt
# Description:  The turned sprite test (#573): main.c writes the corners liblayer2d's sprite_turn_corners gives
#               over scene.h's grid to VDP1 VRAM and draws scene.h's sprites turned through sprite_turn_add;
#               sprite_turn.py checks both against the exact rotation of sprite_turn.h's rounding. The two control
#               discs must fail it: sprite_turn_apart rounds each product on its own, sprite_turn_moved draws each
#               sprite a dot right of its turn. sprite_turn_sides turns grid and sprites with sprite_turn_fine.h's
#               other rule, A and the sides walked, every product taken to 16.16 on its own (#577).
# Version:      0.2.0
# Created:      08-12-2026
# Modified:     08-12-2026 (0.2.0: the disc of the other rule, #577)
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

saturn_add_disc(sprite_turn_sides
	SOURCES main.c
	LIBRARIES layer2d
	IP_TITLE "SATURN-FULLSET SPRITE TURN SIDES"
)
target_compile_definitions(sprite_turn_sides PRIVATE SPRITE_TURN_OPTION=1)
