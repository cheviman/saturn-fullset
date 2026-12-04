/**
 *    Name:         main.c
 *    Description:  The test program of #443: one INTBACK answer lost, and the pads read again after it. The disc
 *                  waits for the pad's Down, masks the SMPC's interrupt across one VBLANK-IN so that the INTBACK
 *                  issued at the first one gets no answer, counts the collections the next fields complete and
 *                  waits for Down released. The no-drop disc does the same without the mask. The results are
 *                  written out through the native emulator's debug port.
 *    Version:      0.1.0
 *    Created:      03-12-2026
 *    Modified:     03-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <stdint.h>
#include <stdio.h>

//ok, 03-12-2026
/* 1 masks the SMPC's interrupt for a field, 0 doesn't (the no-drop disc): CMakeLists.txt builds both */
#ifndef DROP
#define DROP (1)
#endif
/* The fields the disc waits for the pad's Down, which the test holds from before it is read */
#define PAD_WAIT_FIELDS (300)
/* The fields after the drop whose collections are counted: Down is still held through them */
#define COUNT_FIELDS (60)
/* The fields the disc waits for Down released, which the test does after COUNT_FIELDS: a collection that stopped
 * leaves the last one's buttons as they were, so Down read held proves nothing */
#define RELEASE_FIELDS (200)
/* The byte port the native emulator's --mednafen-debug writes to a file, the one Janus's mednafen-debug dbgio device
 * writes */
#define MEDNAFEN_DEBUG_PORT (0x22100001UL)

static smpc_peripheral_digital_t _digital;

static void
_print(const char *text)
{
	while (*text != '\0') {
		*(volatile uint8_t *)MEDNAFEN_DEBUG_PORT = (uint8_t)*text++;
	}
}

/* Whether the last complete collection had Down pressed on port 1; fresh says whether one completed since the last
 * call */
static bool
_down_read(bool *fresh)
{
	const bool complete = smpc_peripheral_process();

	if (fresh != NULL) {
		*fresh = complete;
	}

	smpc_peripheral_digital_port(1, &_digital);

	return (_digital.pressed.button.down != 0);
}

int
main(void)
{
	uint32_t down = 0;

	for (uint32_t field = 0; field < PAD_WAIT_FIELDS; field++) {
		if (_down_read(NULL)) {
			down = 1;

			break;
		}

		vdp2_tvmd_vblank_in_next_wait(1);
	}

	/* The VBLANK-IN handler issues an INTBACK (the SMPC's collection starts at VBLANK-OUT, ST-169-R1 p.17); masked
	 * from right after it to right after the next VBLANK-IN, its status and data are never taken, its collection
	 * runs out of time at that VBLANK-IN (p.50) and the answer is lost. That VBLANK-IN's handler sees it still
	 * pending with the interrupt masked. The status's own interrupt comes ~300 us after the issue (p.17): masked
	 * before it or after, the INTBACK gets no CONTINUE in time. */
	vdp2_tvmd_vblank_in_next_wait(1);

#if DROP
	scu_ic_mask_chg(SCU_IC_MASK_ALL, SCU_IC_MASK_SYSTEM_MANAGER);
#endif

	vdp2_tvmd_vblank_in_next_wait(1);

#if DROP
	scu_ic_mask_chg(~SCU_IC_MASK_SYSTEM_MANAGER, SCU_IC_MASK_NONE);
#endif

	/* The masked field's collection, if any, is taken now and not counted */
	(void)_down_read(NULL);

	uint32_t collections = 0;

	for (uint32_t field = 0; field < COUNT_FIELDS; field++) {
		vdp2_tvmd_vblank_in_next_wait(1);

		bool fresh;

		(void)_down_read(&fresh);

		collections += fresh ? 1 : 0;
	}

	/* The fields until Down read released, the one that read it included; 0, never */
	uint32_t release = 0;

	for (uint32_t field = 1; field <= RELEASE_FIELDS; field++) {
		vdp2_tvmd_vblank_in_next_wait(1);

		if (!_down_read(NULL)) {
			release = field;

			break;
		}
	}

	char line[96];

	snprintf(line, sizeof(line), "drop %d down %lu collections %lu release %lu\n", (int)DROP, (unsigned long)down,
	    (unsigned long)collections, (unsigned long)release);
	_print(line);

	_print("done\n");

	while (true) {
	}

	return 0;
}

void
user_init(void)
{
	smpc_peripheral_init();

	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A,
	    VDP2_TVMD_VERT_240);

	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE),
	    RGB1555(1, 0, 0, 0));

	vdp2_tvmd_display_set();
}
