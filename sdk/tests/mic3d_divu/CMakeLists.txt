# Name:         CMakeLists.txt
# Description:  The DIVU handler on the slave with two copies of libmic3d (#1168): mic3d_divu, a program with two
#               overlays that each have their own, in two regions so both stay loaded. It checks too that an overflow
#               saturates while no DIVU level is raised (#1198), and mic3d_divu_master, the same program, that with the
#               master's raised its assert stops it. mic3d_divu.py runs and checks them.
# Version:      0.2.1
# Created:      29-12-2026
# Modified:     29-12-2026 (0.2.1: mic3d_divu_master has DIVUA alone, #1198)
# Author:       Sebastian Toyos

saturn_add_overlay(mic3d_divu DIVUA SOURCES lib_a.c LIBRARIES mic3d REGION ONE)
saturn_add_overlay(mic3d_divu DIVUB SOURCES lib_b.c LIBRARIES mic3d REGION TWO)
saturn_add_disc(mic3d_divu
	SOURCES main.c
	LIBRARIES mic3d
	OVERLAY_REGION ONE HIGH 0x20000 TWO LOW 0x20000
	IP_TITLE "SATURN-FULLSET MIC3D DIVU")
# It stops before DIVUB would draw, and calls nothing of it: ld would leave that overlay empty, which satpack refuses.
saturn_add_overlay(mic3d_divu_master DIVUA SOURCES lib_a.c LIBRARIES mic3d REGION ONE)
saturn_add_disc(mic3d_divu_master
	SOURCES main.c
	LIBRARIES mic3d
	OVERLAY_REGION ONE HIGH 0x20000
	IP_TITLE "SATURN-FULLSET MIC3D DIVU")
target_compile_definitions(mic3d_divu_master PRIVATE DIVU_TEST_MASTER)
