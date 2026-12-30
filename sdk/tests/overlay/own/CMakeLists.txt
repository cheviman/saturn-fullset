# Name:         CMakeLists.txt
# Description:  The overlay test's header of another folder (#1232): made here, by a target of the project's that the
#               program waits for.
# Version:      0.1.0
# Created:      30-12-2026
# Modified:     30-12-2026
# Author:       Sebastian Toyos

overlay_own_header(own_folder)
add_custom_target(overlay_own_folder DEPENDS "${_own}/own_folder.h")
