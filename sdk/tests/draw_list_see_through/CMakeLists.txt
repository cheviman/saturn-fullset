# Name:         CMakeLists.txt
# Description:  The draw_list see-through test (#1164): draw_list_see_through adds scene's see-through sprites with
#               draw_list_see_through_*_add(), draw_list_see_through_hand draws what they cover again by hand, and the
#               control, draw_list_see_through_plain, adds them plainly. draw_list_see_through_refuse fills lists with no
#               room for the copies and draw_list_see_through_cost times the call. draw_list_see_through_cover,
#               _cover_none and _cover_plain draw a see-through sprite over the rows the erase doesn't reach, with
#               draw_list_erase_cover_add(), without a cover and with a plain polygon (its control).
#               draw_list_see_through.py checks them.
# Version:      0.1.0
# Created:      29-12-2026
# Modified:     29-12-2026
# Author:       Sebastian Toyos

# saturn_add_disc of main.c with the variant's definition.
function(draw_list_see_through_disc name title definition)
	saturn_add_disc(${name}
		SOURCES main.c
		LIBRARIES layer2d
		IP_TITLE "${title}"
	)
	if(NOT definition STREQUAL "")
		target_compile_definitions(${name} PRIVATE ${definition})
	endif()
endfunction()

draw_list_see_through_disc(draw_list_see_through "SATURN-FULLSET DRAW LIST SEE THROUGH" "")
draw_list_see_through_disc(draw_list_see_through_hand "SATURN-FULLSET DRAW LIST SEE THROUGH HAND" SEE_THROUGH_HAND=1)
draw_list_see_through_disc(draw_list_see_through_plain "SATURN-FULLSET DRAW LIST SEE THROUGH PLAIN" SEE_THROUGH_PLAIN=1)
draw_list_see_through_disc(draw_list_see_through_refuse "SATURN-FULLSET DRAW LIST SEE THROUGH REFUSE" SEE_THROUGH_REFUSE=1)
draw_list_see_through_disc(draw_list_see_through_cost "SATURN-FULLSET DRAW LIST SEE THROUGH COST" SEE_THROUGH_COST=1)
draw_list_see_through_disc(draw_list_see_through_cover "SATURN-FULLSET DRAW LIST SEE THROUGH COVER" SEE_THROUGH_COVER=1)
draw_list_see_through_disc(draw_list_see_through_cover_none "SATURN-FULLSET DRAW LIST SEE THROUGH NO COVER"
	SEE_THROUGH_COVER=2)
draw_list_see_through_disc(draw_list_see_through_cover_plain "SATURN-FULLSET DRAW LIST SEE THROUGH PLAIN COVER"
	SEE_THROUGH_COVER=3)
