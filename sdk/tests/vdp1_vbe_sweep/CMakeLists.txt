# Name:         CMakeLists.txt
# Description:  The disc that finds where in the V blank the VDP1 looks at TVMR's VBE (#977): VBE, or FBCR, written a
#               tenth of a line later each time, and whether the blank's erase ran. Its controls are two sweeps of its
#               own. Shown on the screen for a console and left in VDP2 VRAM for sdk/tests/vdp1_vbe_sweep.py.
# Version:      0.1.0
# Created:      22-12-2026
# Modified:     22-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(vdp1_vbe_sweep
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET VDP1 VBE SWEEP"
)
