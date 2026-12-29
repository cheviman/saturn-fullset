# Name:         CMakeLists.txt
# Description:  The DIVU handler on the slave with two copies of libmic3d (#1168): mic3d_divu, a program with two
#               overlays that each have their own, in two regions so both stay loaded. mic3d_divu.py runs and checks it.
# Version:      0.1.0
# Created:      29-12-2026
# Author:       Sebastian Toyos

saturn_add_overlay(mic3d_divu DIVUA SOURCES lib_a.c LIBRARIES mic3d REGION ONE)
saturn_add_overlay(mic3d_divu DIVUB SOURCES lib_b.c LIBRARIES mic3d REGION TWO)
saturn_add_disc(mic3d_divu
	SOURCES main.c
	LIBRARIES mic3d
	OVERLAY_REGION ONE HIGH 0x20000 TWO LOW 0x20000
	IP_TITLE "SATURN-FULLSET MIC3D DIVU")
