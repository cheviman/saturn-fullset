# Name:         CMakeLists.txt
# Description:  notice_halt (#1204) from the V-blank-in's handler and from main, with a VDP1 list, a DMA and a slave job on
#               their way: main.c's discs, which sdk/tests/notices_halt.py runs.
# Version:      0.1.0
# Created:      29-12-2026
# Author:       Sebastian Toyos

set(_quiet HALT_QUIET)
set(_quiet_stop HALT_QUIET HALT_STOP)
set(_quiet_picture HALT_QUIET HALT_PICTURE)
set(_quiet_picture_fixed HALT_QUIET HALT_PICTURE HALT_FIXED)
set(_handler HALT_HANDLER)
set(_handler_picture HALT_HANDLER HALT_PICTURE)
set(_handler_picture_fixed HALT_HANDLER HALT_PICTURE HALT_FIXED)
set(_main "")
set(_main_picture HALT_PICTURE)
# The controls: notice_stop where notice_halt has to be.
set(_stop_handler HALT_STOP HALT_HANDLER)
set(_stop_main HALT_STOP)

foreach(_case IN ITEMS quiet quiet_stop quiet_picture quiet_picture_fixed handler handler_picture handler_picture_fixed
    main main_picture stop_handler stop_main)
	saturn_add_disc(notices_halt_${_case}
		SOURCES main.c
		LIBRARIES layer2d
		IP_TITLE "SATURN-FULLSET HALT"
	)
	if(_${_case})
		target_compile_definitions(notices_halt_${_case} PRIVATE ${_${_case}})
	endif()
endforeach()
