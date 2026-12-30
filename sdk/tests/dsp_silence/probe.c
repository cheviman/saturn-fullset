/**
 *    Name:         probe.c
 *    Description:  What the SCSP's DSP makes of a word of sound RAM read as a float, and what it writes for a zero
 *                  (scsp/dsp.h, SCSP_DSP_RING_SILENCE_FLOAT, #1238). A disc for the console: its figures are on the screen
 *                  and on the SCI.
 *    Version:      0.1.0
 *    Created:      30-12-2026
 *    Modified:     30-12-2026
 *    Author:       Sebastian Toyos
 *
 *    A program reads one word, outside the ring (TABLE), twice: as a float into MEMS 0 and as it is into MEMS 1, which the
 *    CPU reads back (ST-077-R2 p. 33, Figure 4.7, and p. 107). The float goes out by EFREG 0 too, negated, in case MEMS
 *    can't be read. It also writes a zero as a float to the next word. The raw column is the control: it must be the word
 *    with two zeros after it.
 *
 *    //? The steps' bits are the native emulator's (scsp_cd_level.c).
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>

/* Where the word is: a place nothing else has, on RBP's boundary; this program has no driver. */
#define RING			0x60000
#define WORD_ZERO_WRITTEN	1

#define REGISTER(offset)	((volatile uint16_t *)(0x25B00000UL + (offset)))
#define SOUND_WORDS(address)	((volatile uint16_t *)(0x25A00000UL + (address)))
#define DSP_MEMS		0xE00
#define DSP_EFREG		0xEC0

#define STEPS			12
#define COEF_MINUS_ONE		((uint16_t)0x8000)	/* -4096 at the word's top: -1 */
/* The second word of a step: X is INPUTS, Y is COEF's, what INPUTS is, and a read taken into a MEMS. */
#define X_INPUTS		(1 << 15)
#define Y_COEF			(1 << 13)
#define IRA_MEMS_0		(0 << 6)
#define IWT(mems)		(0x0020 | (mems))
/* The third. */
#define TABLE			(1 << 15)
#define MWT			(1 << 14)
#define MRT			(1 << 13)
#define EWT_0			(1 << 12)
#define ZERO			(1 << 1)
/* The fourth: COEF 1, NOFL and MADRS 1. */
#define COEF_1			(1 << 9)
#define NOFL			(1 << 8)
#define ADDRESS_1		(1 << 2)

/* An access to sound RAM is at an odd step, and what it reads is taken two steps later. */
static const uint16_t _steps[STEPS][SCSP_DSP_STEP_WORDS] = {
	[1] = { 0, 0, TABLE | MRT, 0 },
	[3] = { 0, IWT(0), 0, 0 },
	[5] = { 0, 0, TABLE | MRT, NOFL },
	[7] = { 0, IWT(1), 0, 0 },
	[8] = { 0, X_INPUTS | Y_COEF | IRA_MEMS_0, ZERO, 0 },
	[9] = { 0, 0, EWT_0, 0 },
	[10] = { 0, Y_COEF, ZERO, COEF_1 },
	[11] = { 0, 0, TABLE | MWT, ADDRESS_1 }
};
static const uint16_t _coef[2] = { COEF_MINUS_ONE, 0 };
static const uint16_t _madrs[2] = { 0, WORD_ZERO_WRITTEN };

static const uint16_t _words[] = {
	0x0000, 0x6000, 0x0001, 0x07FF, 0x0800, 0x5800, 0x6001, 0x67FF, 0x6800, 0x7800, 0x8000, 0xE000
};

#define WORDS			(sizeof(_words) / sizeof(*_words))

static uint32_t
_mems_get(uint32_t mems)
{
	const volatile uint16_t * const at = &REGISTER(DSP_MEMS)[2 * mems];

	return ((uint32_t)at[1] << 8) | (at[0] & 0xFF);
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
	vdp2_sync();
	vdp2_sync_wait();
}

void
main(void)
{
	const scsp_dsp_program_t program = {
		.coef = _coef, .madrs = _madrs, .steps = &_steps[0][0],
		.coef_count = 2, .madrs_count = 2, .step_count = STEPS
	};

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	scsp_init();

	const int32_t loaded = scsp_dsp_program_load(&program, RING);

	printf("start, load %ld\n", (long)loaded);
	dbgio_printf("\x1b[2J\x1b[1;1Hdsp_float 0.1.0 (#1238) load %ld\n\nword  float    raw  -efreg\n", (long)loaded);
	for (uint32_t i = 0; i < WORDS; i++) {
		SOUND_WORDS(RING)[0] = _words[i];
		vdp2_tvmd_vblank_in_next_wait(2);

		const uint32_t as_float = _mems_get(0);
		const uint32_t as_it_is = _mems_get(1);
		const uint16_t out = (uint16_t)-(int16_t)REGISTER(DSP_EFREG)[0];

		printf("%04X %06lX %06lX %04X\n", _words[i], (unsigned long)as_float, (unsigned long)as_it_is, out);
		dbgio_printf("%04X %06lX %06lX %04X\n", _words[i], (unsigned long)as_float, (unsigned long)as_it_is, out);
	}
	SOUND_WORDS(RING)[WORD_ZERO_WRITTEN] = 0x5A5A;
	vdp2_tvmd_vblank_in_next_wait(2);

	const uint16_t written = SOUND_WORDS(RING)[WORD_ZERO_WRITTEN];

	printf("a zero written as a float %04X\nend\n", written);
	dbgio_printf("\na zero written as a float %04X\n", written);
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
	while (true) {
	}
}
