# Name:         CMakeLists.txt
# Description:  The libfiber sample (#738): the program and two fibers take turns painting the back screen's bands,
#               and its control disc, which never yields to them.
# Version:      0.1.0
# Created:      13-12-2026
# Modified:     13-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(fiber
	SOURCES main.c
	LIBRARIES fiber
	IP_TITLE "SATURN-FULLSET FIBER"
)

saturn_add_disc(fiber_control
	SOURCES main.c
	LIBRARIES fiber
	IP_TITLE "SATURN-FULLSET FIBER CONTROL"
)
target_compile_definitions(fiber_control PRIVATE FIBER_CONTROL=1)
