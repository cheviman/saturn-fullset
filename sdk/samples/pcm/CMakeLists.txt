# Name:         CMakeLists.txt
# Description:  The pcm sample (#84): two WAVs the build converts with satasset (FORMAT pcm), copied into
#               sound RAM and played on SCSP slots 0 (16 bits) and 1 (8 bits) by the SH-2 alone. Its check,
#               sdk/tests/pcm_sample.py, reads the WAVs with Python's wave module and the sound RAM and
#               slots htmlsaturn's headless leaves; the control disc loads and keys on nothing, and must fail.
# Version:      0.1.0
# Created:      21-11-2026
# Modified:     21-11-2026
# Author:       Sebastian Toyos

saturn_add_disc(pcm
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET PCM"
)
saturn_add_asset(pcm tone16.wav FORMAT pcm)
saturn_add_asset(pcm tone8.wav FORMAT pcm)

# The control: PCM_CONTROL leaves sound RAM and the slots as the BIOS left them (main.c).
saturn_add_disc(pcm_control
	SOURCES main.c
	IP_TITLE "SATURN-FULLSET PCM CONTROL"
)
saturn_add_asset(pcm_control tone16.wav FORMAT pcm)
saturn_add_asset(pcm_control tone8.wav FORMAT pcm)
target_compile_definitions(pcm_control PRIVATE PCM_CONTROL=1)
