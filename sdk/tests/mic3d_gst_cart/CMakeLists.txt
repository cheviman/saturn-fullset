# Name:         CMakeLists.txt (sdk/tests/mic3d_gst_cart)
# Description:  The discs of #1195: mic3d_gst_cart is tests/mic3d's first lit disc with its Gouraud tables, the
#               program's and libmic3d's, in the 4 MB RAM cartridge, and draws what mic3d_light0 draws;
#               mic3d_gst_sources puts tables from each memory gst_put takes and then from one it refuses
#               (sources.c). mic3d_gst_cart.py runs them.
# Version:      0.1.0
# Created:      29-12-2026
# Modified:     29-12-2026
# Author:       Sebastian Toyos

saturn_add_disc(mic3d_gst_cart
	SOURCES ../mic3d/main.c
	LIBRARIES mic3d
	IP_TITLE "SATURN-FULLSET MIC3D"
)
# DEBUG: the discs keep their own asserts (janus-assert.specs)
target_compile_definitions(mic3d_gst_cart PRIVATE DEBUG MIC3D_LIGHT_CASE=0 MIC3D_GST_CART)

saturn_add_disc(mic3d_gst_sources
	SOURCES sources.c
	LIBRARIES mic3d
	IP_TITLE "SATURN-FULLSET MIC3D"
)
target_compile_definitions(mic3d_gst_sources PRIVATE DEBUG)
