/**
 *    Name:         main.c
 *    Description:  The display-off probe (#249): what the console shows while TVMD's DISP is 0, with a red back
 *                  screen, under BDCLMD 1 and under BDCLMD 0. The native shows the blanking's black (vdp2.cpp's
 *                  VDP2_BLANKING_RGB, the reading of ST-058-R2); the console's photo settles it.
 *    Version:      0.1.0
 *    Created:      29-11-2026
 *    Modified:     29-11-2026
 *    Author:       Sebastian Toyos
 *
 *    Four phases of DISPOFF_PHASE_MS each, in a loop, timed by the CPU's FRT: with DISP 0 the VBLANK bit of TVSTAT
 *    always reads 1 (ST-058-R2 p.21), so the blanking cannot pace the program while the display is off.
 *
 *      A  DISP 1, BDCLMD 1, back screen green   the control: the picture is the back screen
 *      B  DISP 0, BDCLMD 1, back screen red     what goes out with the display off and BDCLMD on the back screen
 *      C  DISP 1, BDCLMD 0, back screen blue    the control
 *      D  DISP 0, BDCLMD 0, back screen red     what goes out with the display off and BDCLMD on black
 *
 *    The controls have their own colours so a phase that shows red (or black) is known by the one before it:
 *    after green it is B, after blue it is D. Read on the console: black in B and D is the manual's reading (the
 *    native's), red in B and black in D is the border's reading (BDCLMD decides), red in both is the back screen.
 *
 *    TVMD and the back screen are written by hand, not through vdp2_tvmd_display_clear() and vdp2_sync(): Janus's
 *    vdp2_tvmd_display_clear() clears BDCLMD with DISP, and phase B needs DISP 0 with BDCLMD 1.
 */

#include <stdint.h>

#include <janus.h>

// TVMD (180000H, ST-058-R2 p.16; the bit configuration map, p.267): DISP bit 15, BDCLMD bit 8 (the border:
// 0 black, 1 the back screen); LSMD, VRESO and HRESO at 0 are 320 x 224, non-interlaced.
#define DISPOFF_TVMD_DISP	0x8000
#define DISPOFF_TVMD_BDCLMD	0x0100
#define DISPOFF_TVMD_320X224	0x0000

// The back screen: one colour (BKTAU's BKCLMD, bit 15, at 0), the word at VRAM ((BKTAU & 7) << 16 | BKTAL) * 2
// (p.176): the last word of VRAM bank B1, where the samples keep it.
#define DISPOFF_BACK_OFFSET	0x07FFFEUL
#define DISPOFF_BKTAU		((DISPOFF_BACK_OFFSET >> 1) >> 16)
#define DISPOFF_BKTAL		((DISPOFF_BACK_OFFSET >> 1) & 0xFFFF)

// The back screen's colours, RGB555 (B bits 14-10, G 9-5, R 4-0, p.176)
#define DISPOFF_GREEN		0x03E0
#define DISPOFF_RED		0x001F
#define DISPOFF_BLUE		0x7C00

// Each phase, in milliseconds: five seconds, long enough to photograph.
#define DISPOFF_PHASE_MS	5000UL

typedef struct {
	uint16_t tvmd;
	uint16_t back;
} dispoff_phase_t;

static const dispoff_phase_t _phases[] = {
	{ DISPOFF_TVMD_DISP | DISPOFF_TVMD_BDCLMD | DISPOFF_TVMD_320X224, DISPOFF_GREEN },	// A
	{ DISPOFF_TVMD_BDCLMD | DISPOFF_TVMD_320X224, DISPOFF_RED },				// B
	{ DISPOFF_TVMD_DISP | DISPOFF_TVMD_320X224, DISPOFF_BLUE },				// C
	{ DISPOFF_TVMD_320X224, DISPOFF_RED }							// D
};

#define DISPOFF_PHASES		(sizeof(_phases) / sizeof(_phases[0]))

// The FRC, read again when its upper byte changed between two reads.
//? #313: the native has no FRT TEMP register (SH7604 section 11.3, p.304), so a carry out of FRCL between
//? cpu_frt_count_get()'s two byte reads gives a value 256 low, a step of about 65,280 ticks, and the phases ended
//? after 2 frames. On the console the read through TEMP is whole and this loop reads once more; it goes with #313.
static uint16_t
_frc_get(void)
{
	volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

	while (true) {
		const uint16_t count = cpu_frt_count_get();

		if (cpu_ioregs->frch == (uint8_t)(count >> 8)) {
			return count;
		}
	}
}

// Waits ms milliseconds on the FRT, adding the 16-bit counter's steps so its wraps don't matter.
static void
_wait_ms(uint32_t ms)
{
	const uint32_t target = ms * cpu_frt_count_1ms_get();
	uint32_t ticks = 0;
	uint16_t last = _frc_get();

	while (ticks < target) {
		const uint16_t now = _frc_get();

		ticks += (uint16_t)(now - last);
		last = now;
	}
}

int
main(void)
{
	cpu_frt_init(CPU_FRT_CLOCK_DIV_128);

	MEMORY_WRITE(16, VDP2(BKTAU), DISPOFF_BKTAU);
	MEMORY_WRITE(16, VDP2(BKTAL), DISPOFF_BKTAL);

	while (true) {
		for (uint32_t i = 0; i < DISPOFF_PHASES; i++) {
			// The colour first, then TVMD: the phase starts with its back screen in place.
			MEMORY_WRITE(16, VDP2_VRAM(DISPOFF_BACK_OFFSET), _phases[i].back);
			MEMORY_WRITE(16, VDP2(TVMD), _phases[i].tvmd);
			_wait_ms(DISPOFF_PHASE_MS);
		}
	}

	return 0;
}
