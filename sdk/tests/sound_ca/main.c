/**
 *    Name:         main.c
 *    Description:  The CA probe's SH-2 program (#403): loads the 68000's probe (probe.c) into sound RAM, starts it,
 *                  waits for its results and shows them on the screen, for a photograph on the console and for
 *                  sound_ca.py on the native emulator, which reads them from its dump of sound RAM.
 *    Version:      0.2.0
 *    Created:      05-12-2026
 *    Modified:     23-12-2026 (0.2.0: CA after a write to MSLC, #990)
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <stdbool.h>
#include <stdint.h>

#include "sound_ca.h"

// The probe, put in this program by saturn_embed_m68k_program (sdk/cmake/saturn_m68k.cmake).
extern const uint8_t sound_ca_probe_m68k[];
extern const uint8_t sound_ca_probe_m68k_end[];

// Sound RAM as the SH-2 sees it, through the cache-through area, in the 16-bit words of the 68000's bus to it
// (tests/m68k/main.c).
#define SOUND_RAM(x)		(0x25A00000UL + (x))
#define RESULT(w)		(*(volatile uint16_t *)SOUND_RAM(SCA_RESULTS + 2 * (uint32_t)(w)))
#define CASE(c, w)		RESULT(SCA_W_CASES + (uint32_t)(c) * SCA_CASE_WORDS + (w))

// The DSP's microprogram (ST-077-R2 p. 32, 128 steps of 64 bits at $800) and the common control register (p. 5 and
// 28-29: MEM4MB, MVOL), as scsp_sound_init() writes them: the DSP the BIOS left running writes its ring into sound RAM
// (scsp_sound.c's measurement), and MEM4MB must be set before sound RAM is used.
#define SCSP_DSP_MPRO		0x800
#define SCSP_DSP_MPRO_WORDS	(128 * 4)
#define SCSP_COMMON_CONTROL	0x400
#define SCSP_MEM4MB		(1 << 9)
#define SCSP_MVOL_MAX		0xF

// How long the probe may take, in frames: its cases and its calibration take some 46,000 samples, about 1 s (each
// case SCA_READ_TICKS ticks after its key on, the replays up to 3 blocks before it to reach CA 2, the release's wait
// and the calibration's tick); ten times that before it's given up on.
#define FRAMES_MAX		600
// The changes shown a case: what a stale CA would be is in the first two or three.
#define CHANGES_SHOWN		2

// The back screen's colour word: the last word of VDP2 VRAM, as the other tests have it.
#define BACK_SCREEN_ADDR	VDP2_VRAM_ADDR(3, 0x01FFFE)

static const char *const _names[SCA_CASES] = { "never played", "replayed", "at once" };

static uint32_t
_long(uint32_t c, uint32_t w)
{
	return ((uint32_t)CASE(c, w) << 16) | CASE(c, w + 1);
}

static void
_show(uint32_t frames)
{
	const bool done = (RESULT(SCA_W_STATE) == SCA_STATE_DONE);

	dbgio_printf("\x1b[2J\x1b[1;1HCA probe 0.2.0 (#403 #990)%s\n", (RESULT(SCA_W_MODEL) != 0) ? "  MODEL" : "");
	if (RESULT(SCA_W_MAGIC) != SCA_MAGIC) {
		dbgio_printf("\nthe 68000 never ran (magic %04X)\n", RESULT(SCA_W_MAGIC));
		dbgio_flush();
		return;
	}
	dbgio_printf("%s after %lu frames\n", done ? "done" : "NOT DONE", (unsigned long)frames);
	for (uint32_t c = 0; c < SCA_CASES; c++) {
		dbgio_printf("\n%s, slot %u: CA %u, at key on %u\n", _names[c], CASE(c, SCA_C_SLOT),
		    CASE(c, SCA_C_CA_BEFORE), CASE(c, SCA_C_CA_KEY_ON));
		dbgio_printf(" first %04X, %lu reads, tick at %lu, %u changes\n", CASE(c, SCA_C_FIRST),
		    (unsigned long)_long(c, SCA_C_READS), (unsigned long)_long(c, SCA_C_TICK_READ),
		    CASE(c, SCA_C_CHANGES) + CASE(c, SCA_C_LOST));
		const uint32_t shown = (CASE(c, SCA_C_CHANGES) < CHANGES_SHOWN) ? CASE(c, SCA_C_CHANGES) : CHANGES_SHOWN;
		for (uint32_t i = 0; i < shown; i++) {
			const uint32_t at = SCA_C_CHANGE + i * SCA_CHANGE_WORDS;
			dbgio_printf(" CA %u from read %lu, tick %u\n", CASE(c, at), (unsigned long)_long(c, at + 1),
			    CASE(c, at + 3));
		}
	}
	// The reads a sample, in hundredths: SCA_M_PASSES passes of SCA_MSLC_READS in SCA_M_TICKS ticks of SCA_TICK samples.
	const uint32_t rate = (uint32_t)RESULT(SCA_W_MSLC + SCA_M_PASSES) * SCA_MSLC_READS * 100 / (SCA_M_TICKS * SCA_TICK);

	dbgio_printf("\nMSLC changed, %u times: the new CA\n", SCA_MSLC_TRIALS);
	dbgio_printf(" from read %u to %u, sum %u\n", RESULT(SCA_W_MSLC + SCA_M_MIN), RESULT(SCA_W_MSLC + SCA_M_MAX),
	    RESULT(SCA_W_MSLC + SCA_M_SUM));
	dbgio_printf(" never %u, back %u, %lu.%02lu reads a sample\n", RESULT(SCA_W_MSLC + SCA_M_NEVER),
	    RESULT(SCA_W_MSLC + SCA_M_BACK), (unsigned long)(rate / 100), (unsigned long)(rate % 100));
	dbgio_flush();
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_SCREEN_ADDR, RGB1555(1, 0, 0, 0));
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
	// The 68000 stopped before its memory is written; the DSP's program cleared; then the probe copied and started.
	smpc_smc_sndoff_call();
	volatile uint16_t *const mpro = (volatile uint16_t *)SCSP(SCSP_DSP_MPRO);
	for (uint32_t i = 0; i < SCSP_DSP_MPRO_WORDS; i++) {
		mpro[i] = 0;
	}
	*(volatile uint16_t *)SCSP(SCSP_COMMON_CONTROL) = SCSP_MEM4MB | SCSP_MVOL_MAX;

	// The link script ends the image on a word (tests/m68k/main.c).
	const uint16_t *src = (const uint16_t *)(const void *)sound_ca_probe_m68k;
	const uint16_t *const end = (const uint16_t *)(const void *)sound_ca_probe_m68k_end;
	volatile uint16_t *dst = (volatile uint16_t *)SOUND_RAM(0);
	while (src < end) {
		*dst++ = *src++;
	}
	for (uint32_t w = 0; w < SCA_RESULTS_WORDS; w++) {
		RESULT(w) = 0;
	}
	smpc_smc_sndon_call();

	// Each look at the results is a read of sound RAM, which takes the 68000's turn there: once a frame.
	uint32_t frames = 0;
	while (RESULT(SCA_W_STATE) != SCA_STATE_DONE && frames < FRAMES_MAX) {
		vdp2_sync();
		vdp2_sync_wait();
		frames++;
	}
	_show(frames);

	while (true) {
		vdp2_sync();
		vdp2_sync_wait();
	}
}
