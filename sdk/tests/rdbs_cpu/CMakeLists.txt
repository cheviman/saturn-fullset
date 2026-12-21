# Name:         CMakeLists.txt
# Description:  The RDBS disc (#34): compress's memcpy control into high work RAM and VDP2 VRAM banks A0, A1 and B0,
#               display off, under four RAMCTL values in turn; sdk/tests/rdbs_cpu.py reads the record. The control
#               never writes RAMCTL, and the script must fail on its read-back.
# Version:      0.1.1
# Created:      08-12-2026
# Modified:     21-12-2026 (0.1.1: compress's control_copy.sx, #926)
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
