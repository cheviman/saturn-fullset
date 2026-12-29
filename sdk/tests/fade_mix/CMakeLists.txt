# Name:         CMakeLists.txt
# Description:  The test of the fade by mix (#1161, liblayer2d's fade.h): fade_mix (colour RAM mode 1) and
#               fade_mix_rgb888 (mode 2) are checked by fade_mix.py picture by picture; fade_mix_control_offset fades
#               by offset instead and must not give the mix's pictures; fade_mix_control_taken gives NBG1 a mix of
#               its own first and must stop on the fade's assert.
# Version:      0.1.0
# Created:      29-12-2026
# Modified:     29-12-2026
# Author:       Sebastian Toyos

foreach(_disc IN ITEMS "fade_mix=0" "fade_mix_rgb888=1" "fade_mix_control_offset=2"
		"fade_mix_control_taken=3")
	string(REPLACE "=" ";" _pair "${_disc}")
	list(GET _pair 0 _name)
	list(GET _pair 1 _control)
	saturn_add_disc(${_name}
		SOURCES main.c
		LIBRARIES layer2d
		IP_TITLE "SATURN-FULLSET FADE MIX"
	)
	target_compile_definitions(${_name} PRIVATE FADE_MIX_CONTROL=${_control})
endforeach()
