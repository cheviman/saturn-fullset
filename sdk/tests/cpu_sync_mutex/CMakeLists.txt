# Name:         CMakeLists.txt
# Description:  The discs of cpu_sync_mutex()'s lock address (#1121, cpu_sync_mutex.py): one program at -O2 and at -Os.
# Version:      0.1.0
# Created:      28-12-2026
# Modified:     28-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(cpu_sync_mutex
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET CPU LOCKS"
)

saturn_add_disc(cpu_sync_mutex_os
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET CPU LOCKS"
)
# After saturn_add_disc's own -O2: the last -O wins
target_compile_options(cpu_sync_mutex_os PRIVATE -Os)
