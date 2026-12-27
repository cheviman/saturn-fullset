/**
 *    Name:         main.c
 *    Description:  The attack disc (cheviman/saturn-chevoz#220): the envelope's first reads and steps after a key on at
 *                  AR 10H (the control: every step seen) and 19H to 1FH, as the 68000 reads $408. A row is the rate,
 *                  the changes, the reads and the value at the first four, and the read the last came at.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#include "scsp_attack.h"

extern const uint8_t scsp_attack_probe_m68k[];
extern const uint8_t scsp_attack_probe_m68k_end[];

#define SOUND_RAM(x)		(0x25A00000UL + (x))
#define RESULT(w)		(*(volatile uint16_t *)SOUND_RAM(SA_RESULTS + 2 * (uint32_t)(w)))
#define SCSP_DSP_MPRO		0x800
#define SCSP_DSP_MPRO_WORDS	(128 * 4)
#define SCSP_COMMON_CONTROL	0x400
#define SCSP_MEM4MB		(1 << 9)
#define SCSP_MVOL_MAX		0xF
#define FIELDS_MAX		900
#define SHOWN			4

static void
_show(void)
{
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	vdp2_sync();
	vdp2_sync_wait();
}

void
main(void)
{
	static const uint8_t rates[SA_RUNS] = { 0x10, 0x19, 0x1A, 0x1B, 0x1C, 0x1D, 0x1E, 0x1F };

	smpc_smc_sndoff_call();
	volatile uint16_t * const mpro = (volatile uint16_t *)SCSP(SCSP_DSP_MPRO);
	for (uint32_t i = 0; i < SCSP_DSP_MPRO_WORDS; i++) {
		mpro[i] = 0;
	}
	*(volatile uint16_t *)SCSP(SCSP_COMMON_CONTROL) = SCSP_MEM4MB | SCSP_MVOL_MAX;

	const uint16_t *src = (const uint16_t *)(const void *)scsp_attack_probe_m68k;
	const uint16_t * const end = (const uint16_t *)(const void *)scsp_attack_probe_m68k_end;
	volatile uint16_t *dst = (volatile uint16_t *)SOUND_RAM(0);

	while (src < end) {
		*dst++ = *src++;
	}
	RESULT(SA_W_STATE) = 0;
	smpc_smc_sndon_call();

	uint32_t fields = 0;

	// Looked at once a field: a read of sound RAM takes the 68000's turn there.
	while ((RESULT(SA_W_STATE) != SA_STATE_DONE) && (fields < FIELDS_MAX)) {
		vdp2_sync();
		vdp2_sync_wait();
		fields++;
	}

	dbgio_printf("\x1b[2J\x1b[1;1Hscsp_attack 0.1.0 (#220) %s\n",
	    (RESULT(SA_W_STATE) == SA_STATE_DONE) ? "done" : "NOT DONE");
	dbgio_printf("$408 low bits (hex) @read after key on\n");
	dbgio_printf("%u reads in %u samples\n\n", RESULT(SA_W_RATE), SA_RATE_TICKS * 256);
	for (uint32_t run = 0; run < SA_RUNS; run++) {
		const uint32_t count = RESULT(SA_WORD(run, SA_R_COUNT));

		dbgio_printf("AR %02X: %u changes, last @%u\n", rates[run],
		    (unsigned int)(count + RESULT(SA_WORD(run, SA_R_LOST))),
		    (count != 0) ? RESULT(SA_WORD(run, SA_R_CHANGE + 2 * (count - 1))) : 0);
		for (uint32_t i = 0; (i < SHOWN) && (i < count); i++) {
			dbgio_printf(" %02X@%u", RESULT(SA_WORD(run, SA_R_CHANGE + 2 * i) + 1),
			    RESULT(SA_WORD(run, SA_R_CHANGE + 2 * i)));
		}
		dbgio_printf("\n");
		printf("scsp_attack: ar %02X:", rates[run]);
		for (uint32_t i = 0; i < count; i++) {
			printf(" %02X@%u", RESULT(SA_WORD(run, SA_R_CHANGE + 2 * i) + 1),
			    RESULT(SA_WORD(run, SA_R_CHANGE + 2 * i)));
		}
		printf("\n");
	}
	printf("scsp_attack: end %u\n", RESULT(SA_W_RATE));
	_show();

	while (true) {
		vdp2_sync();
		vdp2_sync_wait();
	}
}
