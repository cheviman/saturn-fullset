# Name:         CMakeLists.txt
# Description:  The discs of the saved game packer (#1226, save_pack.py): the test, and its control, which changes
#               one packed byte before unpacking.
# Version:      0.1.0
# Created:      30-12-2026
# Modified:     30-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(save_pack
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET SAVE PACK"
)

saturn_add_disc(save_pack_control
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET SAVE PACK"
)
target_compile_definitions(save_pack_control PRIVATE SAVE_PACK_TEST_CONTROL)
