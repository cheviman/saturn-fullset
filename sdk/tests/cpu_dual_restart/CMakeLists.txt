# Name:         CMakeLists.txt
# Description:  The disc of the notifications sent right after the slave is started again (#1089, cpu_dual_restart.py).
# Version:      0.1.0
# Created:      28-12-2026
# Modified:     28-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(cpu_dual_restart
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET SLAVE RESTART"
)
