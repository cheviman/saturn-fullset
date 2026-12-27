# Name:         CMakeLists.txt
# Description:  The reload sample (#28): the asset sample's picture, which janus reload changes on the screen while the
#               program runs, when the PNG is saved again.
# Version:      0.1.0
# Created:      27-12-2026
# Modified:     27-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(reload
	SOURCES main.c
	LIBRARIES layer2d
	IP_TITLE "SATURN-FULLSET RELOAD"
)
saturn_add_asset(reload ../asset/picture.png FORMAT rgb555 RELOAD)
