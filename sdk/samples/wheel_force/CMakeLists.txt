# Name:         CMakeLists.txt
# Description:  The wheel force sample (#1071): the buttons of a wheel or a pad on either port play a spring, a constant
#               force and a shake on the wheels whose adapter makes force (smpc/wheel_force.h, docs/wheel-force.md).
# Version:      0.1.0
# Created:      26-12-2026
# Modified:     26-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(wheel_force
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET WHEEL FORCE"
)
