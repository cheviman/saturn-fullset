# Name:         CMakeLists.txt
# Description:  The VDP1 default environment test (#384): each disc sets the TV modes of cases.h in its clock and
#               Janus's default VDP1 environment in each, and records MODR, TVMR, EWLR and EWRR in VDP2 VRAM;
#               vdp1_env_modes.py checks them against the VDP1 manual on the exclusive monitor (HDTV, the VDP1
#               screen's erase area) and against the earlier registers in the other modes. The controls set the
#               environment the code before #384 set, and the script must fail on the exclusive modes.
# Version:      0.1.0
# Created:      01-12-2026
# Modified:     01-12-2026
# Author:       Sebastian Toyos

foreach(_clock 26 28)
	saturn_add_disc(vdp1_env_modes_${_clock}
		SOURCES main.c
		IP_TITLE "SATURN-FULLSET VDP1 ENV MODES ${_clock}"
	)
	target_compile_definitions(vdp1_env_modes_${_clock} PRIVATE VDP1_ENV_MODES_CLOCK=${_clock})

	saturn_add_disc(vdp1_env_modes_${_clock}_control
		SOURCES main.c
		IP_TITLE "SATURN-FULLSET VDP1 ENV MODES ${_clock} CONTROL"
	)
	target_compile_definitions(vdp1_env_modes_${_clock}_control PRIVATE VDP1_ENV_MODES_CLOCK=${_clock}
		VDP1_ENV_MODES_CONTROL=1)
endforeach()
