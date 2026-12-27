/**
 *    Name:         main.c
 *    Description:  The 68000 timing disc (cheviman/saturn-chevoz#219): what a 68000 instruction takes that only
 *                  fetches, that reads or writes sound RAM and that reads or writes an SCSP register, with no slot
 *                  playing and with all 32. The SH-2 loads probe.c, stays off the sound bus while it runs, and shows
 *                  the cycles of the 68000's clock an instruction.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#include "m68k_timing.h"

extern const uint8_t m68k_timing_probe_m68k[];
extern const uint8_t m68k_timing_probe_m68k_end[];

#define SOUND_RAM(x)		(0x25A00000UL + (x))
#define RESULT(w)		(*(volatile uint16_t *)SOUND_RAM(MT_RESULTS + 2 * (uint32_t)(w)))
#define SCSP_DSP_MPRO		0x800
#define SCSP_DSP_MPRO_WORDS	(128 * 4)
#define SCSP_COMMON_CONTROL	0x400
#define SCSP_MEM4MB		(1 << 9)
// The run takes 12 windows of 0.37 s, about 270 fields; it is looked at after that and then each second.
#define FIELDS_FIRST		330
#define FIELDS_MAX		900

static const char * const _names[MT_KERNELS - 1] = {
	"register move (4)", "RAM read (8)", "RAM write (8)", "reg read (8)", "reg write (8)"
};

static uint32_t
_passes(uint32_t phase, uint32_t k)
{
	return ((uint32_t)RESULT(MT_W_PASSES(phase, k)) << 16) | RESULT(MT_W_PASSES(phase, k) + 1);
}

// Hundredths of a cycle an instruction of kernel k: its pass less the empty kernel's, plus nothing: RTS and the loop
// are in both.
static uint32_t
_cycles(uint32_t phase, uint32_t k)
{
	const uint32_t empty = _passes(phase, 0);
	const uint32_t count = _passes(phase, k);

	if ((empty == 0) || (count == 0)) {
		return 0;
	}

	return (MT_WINDOW_CYCLES * 100 / count - MT_WINDOW_CYCLES * 100 / empty + MT_OPS / 2) / MT_OPS;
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

static void
_show(void)
{
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

void
main(void)
{
	smpc_smc_sndoff_call();
	volatile uint16_t * const mpro = (volatile uint16_t *)SCSP(SCSP_DSP_MPRO);
	for (uint32_t i = 0; i < SCSP_DSP_MPRO_WORDS; i++) {
		mpro[i] = 0;
	}
	*(volatile uint16_t *)SCSP(SCSP_COMMON_CONTROL) = SCSP_MEM4MB;

	const uint16_t *src = (const uint16_t *)(const void *)m68k_timing_probe_m68k;
	const uint16_t * const end = (const uint16_t *)(const void *)m68k_timing_probe_m68k_end;
	volatile uint16_t *dst = (volatile uint16_t *)SOUND_RAM(0);

	while (src < end) {
		*dst++ = *src++;
	}
	RESULT(MT_W_MAGIC) = 0;
	RESULT(MT_W_STATE) = 0;
	dbgio_printf("\x1b[2J\x1b[1;1Hm68k_timing 0.1.0 (#219)\nrunning, 6 s...");
	_show();
	smpc_smc_sndon_call();

	// No access to sound RAM while the probe measures: it would take the 68000's turns.
	uint32_t fields = 0;

	for (; fields < FIELDS_FIRST; fields++) {
		vdp2_sync();
		vdp2_sync_wait();
	}
	while ((RESULT(MT_W_STATE) != MT_STATE_DONE) && (fields < FIELDS_MAX)) {
		for (uint32_t i = 0; i < 60; i++, fields++) {
			vdp2_sync();
			vdp2_sync_wait();
		}
	}
	smpc_smc_sndoff_call();

	dbgio_printf("\x1b[2J\x1b[1;1Hm68k_timing 0.1.0 (#219) %s\n",
	    (RESULT(MT_W_STATE) == MT_STATE_DONE) ? "done" : "NOT DONE");
	dbgio_printf("68000 cycles an instruction\n\n");
	dbgio_printf("instruction (no wait)   idle 32 slot\n");
	for (uint32_t k = 1; k < MT_KERNELS; k++) {
		const uint32_t idle = _cycles(0, k);
		const uint32_t busy = _cycles(1, k);

		dbgio_printf("%-22s %2lu.%02lu %2lu.%02lu\n", _names[k - 1], (unsigned long)(idle / 100),
		    (unsigned long)(idle % 100), (unsigned long)(busy / 100), (unsigned long)(busy % 100));
		printf("m68k_timing: %lu %lu %lu\n", (unsigned long)k, (unsigned long)idle, (unsigned long)busy);
	}
	dbgio_printf("\nempty passes %lu %lu\n", (unsigned long)_passes(0, 0), (unsigned long)_passes(1, 0));
	printf("m68k_timing: end %lu %lu\n", (unsigned long)_passes(0, 0), (unsigned long)_passes(1, 0));
	_show();

	while (true) {
		vdp2_sync();
		vdp2_sync_wait();
	}
}
