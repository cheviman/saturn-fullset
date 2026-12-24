# Name:         CMakeLists.txt
# Description:  The console probes: discs whose text screen answers what only a console can, for a photo. Each has its
#               _control disc, with its reading spoiled: console_probes.py runs both on the native emulator and the
#               control must not pass.
# Version:      0.1.0
# Created:      24-12-2026
# Modified:     24-12-2026
# Author:       Sebastian Toyos

# console_probe(<name> SOURCES <file>... [LIBRARIES <library>...]): the disc and its control.
function(console_probe name)
	cmake_parse_arguments(PARSE_ARGV 1 _probe "" "" "SOURCES;LIBRARIES")
	foreach(_disc IN ITEMS "${name}" "${name}_control")
		saturn_add_disc(${_disc}
			SOURCES ${_probe_SOURCES}
			LIBRARIES ${_probe_LIBRARIES}
			IP_TITLE "SATURN-FULLSET PROBE"
		)
		target_compile_options(${_disc} PRIVATE -Wall -Wextra -Werror)
	endforeach()
	target_compile_definitions(${name}_control PRIVATE CONTROL=1)
endfunction()

console_probe(dma_vdp2 SOURCES dma_vdp2.c)
console_probe(dma_vblank SOURCES dma_vblank.c)
console_probe(list_clear SOURCES list_clear.c)
console_probe(srca_align SOURCES srca_align.c)
console_probe(hires_clear SOURCES hires_clear.c)
