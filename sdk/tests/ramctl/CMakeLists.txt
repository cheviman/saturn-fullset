# Name:         CMakeLists.txt
# Description:  The RAMCTL test (#389): a disc that never sets its colour RAM mode must leave RAMCTL in mode 1, Janus's,
#               with the rotation data bank selects at 0; ramctl.py reads the register from the dump. The control
#               sets mode 0 itself, and the script must fail on CRMD only.
# Version:      0.1.0
# Created:      01-12-2026
# Modified:     01-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(ramctl
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET RAMCTL"
)

saturn_add_disc(ramctl_control
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET RAMCTL CONTROL"
)
target_compile_definitions(ramctl_control PRIVATE RAMCTL_CONTROL=1)
