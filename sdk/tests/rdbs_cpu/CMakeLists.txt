# Name:         CMakeLists.txt
# Description:  The RDBS disc (#34): compress's memcpy control into high work RAM and VDP2 VRAM banks A0, A1 and B0,
#               display off, under four RAMCTL values in turn; sdk/tests/rdbs_cpu.py reads the record. The control
#               never writes RAMCTL, and the script must fail on its read-back. rdbs_cpu_old_mask has the memcpy
#               windows at mask 14, as before #865: the wrap control must catch it.
# Version:      0.2.2
# Created:      08-12-2026
# Modified:     22-12-2026 (0.2.2: control_copy.sx in rdbs_cpu_old_mask too); 21-12-2026 (0.2.1: compress's control_copy.sx, #926; 0.2.0: rdbs_cpu_old_mask, #865), 08-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(rdbs_cpu
	SOURCES main.c ../compress/control_copy.sx
	IP_TITLE "SATURN-FULLSET RDBS CPU"
)
target_include_directories(rdbs_cpu PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../compress)

saturn_add_disc(rdbs_cpu_control
	SOURCES main.c ../compress/control_copy.sx
	IP_TITLE "SATURN-FULLSET RDBS CPU CONTROL"
)
target_include_directories(rdbs_cpu_control PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../compress)
target_compile_definitions(rdbs_cpu_control PRIVATE RDBS_CONTROL=1)

# The control of the wrap control (#865): the memcpy windows at mask 14, as before; rdbs_cpu.py --old-mask must see
# the overflow handler's ticks in the window the wrap falls in.
saturn_add_disc(rdbs_cpu_old_mask
	SOURCES main.c ../compress/control_copy.sx
	IP_TITLE "SATURN-FULLSET RDBS CPU OLD MASK"
)
target_include_directories(rdbs_cpu_old_mask PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../compress)
target_compile_definitions(rdbs_cpu_old_mask PRIVATE COMPRESS_CTL_MASK=14)
