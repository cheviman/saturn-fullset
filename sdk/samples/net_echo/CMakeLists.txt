# Name:         CMakeLists.txt
# Description:  The echo sample (#47): a POSIX client and server, unchanged, between two consoles joined by the link cable.
# Version:      0.1.0
# Created:      27-12-2026
# Modified:     27-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(net_echo
	SOURCES main.c echo.c
	LIBRARIES net
	IP_TITLE "SATURN-FULLSET NET ECHO"
)
# echo.c is any system's program and this one starts it: its main takes another name, and nothing in it changes.
set_source_files_properties(echo.c PROPERTIES COMPILE_DEFINITIONS main=echo_main)
