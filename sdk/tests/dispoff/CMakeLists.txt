# Name:         CMakeLists.txt
# Description:  The display-off probe (#249): main.c cycles TVMD's DISP and BDCLMD over a red back screen, with
#               green and blue control phases, for a photo of the console; the native's frame of each phase is
#               written with chevoz_headless --png.
# Version:      0.1.0
# Created:      29-11-2026
# Modified:     29-11-2026
# Author:       Sebastian Toyos

saturn_add_disc(dispoff
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET DISPLAY OFF"
)
