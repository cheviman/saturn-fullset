# Name:         CMakeLists.txt (sdk/tests/dma_refused)
# Description:  The discs of #1154, one a rule of the SCU's DMA broken in one call, and the control with the same calls
#               made right (main.c). dma_refused.py runs them.
# Version:      0.1.0
# Created:      29-12-2026
# Modified:     29-12-2026
# Author:       Sebastian Toyos

# In the order of main.c's CASE_ numbers
set(_cases control source destination a_bus work_ram b_bus length_0 length_level_1 table_align table enqueue
	xfer_enqueue cmdt_put unread_put)
set(_case 0)
foreach(_name IN LISTS _cases)
	saturn_add_disc(dma_refused_${_name}
		SOURCES main.c
		IP_TITLE "SATURN-FULLSET DMA REFUSE"
	)
	target_compile_definitions(dma_refused_${_name} PRIVATE DMA_REFUSED_CASE=${_case})
	math(EXPR _case "${_case} + 1")
endforeach()
