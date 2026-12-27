# Name:         CMakeLists.txt
# Description:  The split sample (#1097): two scroll planes with a water line that goes down and up, under which their
#               colours, one scroll and one colour offset are others, and a status bar at the bottom. sdk/tests/split.py
#               checks every picture it shows. split_whole is its control: its bar and its water take the whole picture.
# Version:      0.1.0
# Created:      27-12-2026
# Modified:     27-12-2026
# Author:       Sebastian Toyos

foreach(_disc split split_whole)
	saturn_add_disc(${_disc}
		SOURCES main.c
		LIBRARIES layer2d
		IP_TITLE "SATURN-FULLSET SPLIT"
	)
endforeach()
target_compile_definitions(split_whole PRIVATE SPLIT_WHOLE=1)
