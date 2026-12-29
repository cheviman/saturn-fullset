# Name:         CMakeLists.txt
# Description:  The programs sample (#1138): a disc with two programs that start each other, the menu, which is the disc's own,
#               and a level, a saturn_add_program(). PROGRAMS puts both in the root, <NAME>.PRG, for program_exec(). Its check
#               is sdk/tests/programs.py, whose controls are in sdk/tests/programs. sdk/CMakeLists.txt adds this folder only
#               with the 68k toolchain there (saturn_m68k_found): both programs have the sound driver running.
# Version:      0.1.0
# Created:      28-12-2026
# Modified:     28-12-2026
# Author:       Sebastian Toyos

# Before the disc that has it.
saturn_add_program(level SOURCES level.c programs.c)
saturn_add_sound_driver(level)

saturn_add_disc(programs
	SOURCES menu.c programs.c
	PROGRAMS LEVEL level MENU programs
	IP_TITLE "SATURN-FULLSET PROGRAMS"
)
saturn_add_sound_driver(programs)
