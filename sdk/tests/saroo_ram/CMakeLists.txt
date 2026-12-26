# Name:         CMakeLists.txt
# Description:  The discs of the SAROO's 8 MB of RAM (#1062): saroo_ram is the console's, saroo_ram_known runs all its
#               steps over a 4 MB RAM cartridge, and saroo_ram_known_plant is that one with a wrong word put in what it
#               tests, which it must report. saroo_ram.py runs the three on the native emulator.
# Version:      0.1.0
# Created:      26-12-2026
# Modified:     26-12-2026
# Author:       Sebastian Toyos

foreach(_disc IN ITEMS saroo_ram saroo_ram_known saroo_ram_known_plant)
	# Symbols, as cart_reads: on a console a crash's screen is all there is to read.
	saturn_add_disc(${_disc}
		SOURCES main.c
		IP_TITLE "SATURN-FULLSET SAROO RAM"
		CRASH_SYMBOLS ON
	)
	target_compile_options(${_disc} PRIVATE -Wall -Wextra -Werror)
endforeach()
target_compile_definitions(saroo_ram_known PRIVATE KNOWN=1)
target_compile_definitions(saroo_ram_known_plant PRIVATE KNOWN=1 PLANT=1)
