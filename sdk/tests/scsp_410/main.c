/**
 *    Name:         main.c
 *    Description:  The $410 disc (cheviman/saturn-chevoz#202): the 68000 writes $410 one bit at a time and then with
 *                  one bit more each time up to FFFF, and reads it back after each; $40A, $40C and $40E first, the
 *                  same way, as the control. Each access is on the screen and over the SCI before the SH-2 asks for it,
 *                  so a machine that stops names it. The SH-2 polls the answer in sound RAM and gives up on the FRT and
 *                  on a count of reads.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Its history: the 68000 writing FFFF to $410 stopped the console (scsp_readback 0.2.0, 06-12-2026).
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#include "scsp_410.h"

extern const uint8_t scsp_410_probe_m68k[];
extern const uint8_t scsp_410_probe_m68k_end[];

#define SOUND_WORD(a)		(*(volatile uint16_t *)(0x25A00000UL + (a)))
#define MAILBOX(w)		SOUND_WORD(S4_MAILBOX + 2 * (w))
#define SCSP_MPRO		0x800
#define SCSP_MPRO_END		0xC00
#define SCSP_COMMON		0x400
#define SCSP_MEM4MB		(1 << 9)
#define SCSP_410		0x410

#define REGS			4
// A register's steps: 16 single bits, then 15 of one bit more each (0003 up to FFFF).
#define STEPS			31
#define SLICE_TICKS		50000
#define SLICES			10
#define POLLS_PER_SLICE		100000
// Fields a step stays on the screen before its write: the last register's are slow, to be followed by eye or filmed.
#define FIELDS_CONTROL		2
#define FIELDS_410		20

static const uint16_t _regs[REGS] = { 0x40A, 0x40C, 0x40E, SCSP_410 };
// Each step's mark: '.' not yet, '0' written and read back 0, 'x' read back something else.
static char _marks[REGS][STEPS + 1];
static uint16_t _command;
static uint32_t _odd;

static uint16_t
_value(uint32_t step)
{
	return (step < 16) ? (uint16_t)(1U << step) : (uint16_t)((2UL << (step - 15)) - 1);
}

static void
_screen(const char *now)
{
	dbgio_printf("\x1b[2J\x1b[1;1Hscsp_410 0.1.0 (#202)\n");
	dbgio_printf("68000 writes, then reads back.\n");
	dbgio_printf("0: read 0000  x: read other  .: not run\n\n");
	for (uint32_t r = 0; r < REGS; r++) {
		dbgio_printf("$%03X bit 0..15  %.16s\n", _regs[r], _marks[r]);
		dbgio_printf("     0003..FFFF %.15s\n", &_marks[r][16]);
	}
	dbgio_printf("\n%s\n", now);
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

// Waits for a mailbox word to hold value.
static bool
_wait(uint32_t word, uint16_t value)
{
	for (uint32_t s = 0; s < SLICES; s++) {
		cpu_frt_count_set(0);
		for (uint32_t polls = 0; polls < POLLS_PER_SLICE; polls++) {
			if (MAILBOX(word) == value) {
				return true;
			}
			if (cpu_frt_count_get() >= SLICE_TICKS) {
				break;
			}
		}
	}

	return false;
}

static bool
_ask(uint16_t operation, uint16_t reg, uint16_t value, uint16_t *result)
{
	MAILBOX(S4_M_OPERATION) = operation;
	MAILBOX(S4_M_REG) = reg;
	MAILBOX(S4_M_VALUE) = value;
	MAILBOX(S4_M_COMMAND) = ++_command;
	if (!_wait(S4_M_ANSWER, _command)) {
		return false;
	}
	if (result != NULL) {
		*result = MAILBOX(S4_M_RESULT);
	}

	return true;
}

static void
_stop(const char *why)
{
	printf("s410: stop %s\n", why);
	_screen(why);
	for (;;) {
		vdp2_sync();
		vdp2_sync_wait();
	}
}

static void
_step(uint32_t r, uint32_t s)
{
	static char now[80];
	const uint16_t value = _value(s);
	const uint16_t reg = _regs[r];
	const uint32_t fields = (reg == SCSP_410) ? FIELDS_410 : FIELDS_CONTROL;
	uint16_t read = 0;

	snprintf(now, sizeof(now), "NOW: $%03X write %04X", reg, value);
	printf("s410: %03X write %04X\n", reg, value);
	for (uint32_t i = 0; i < fields; i++) {
		_screen(now);
	}
	if (!_ask(S4_WRITE, reg, value, NULL)) {
		_stop("TIMEOUT: no answer to the write");
	}

	snprintf(now, sizeof(now), "NOW: $%03X read after %04X", reg, value);
	printf("s410: %03X read after %04X\n", reg, value);
	_screen(now);
	if (!_ask(S4_READ, reg, 0, &read)) {
		_stop("TIMEOUT: no answer to the read");
	}
	_marks[r][s] = (read == 0) ? '0' : 'x';
	_odd += (read != 0) ? 1 : 0;
	printf("s410: %03X %04X read %04X\n", reg, value, read);

	if (!_ask(S4_WRITE, reg, 0, NULL)) {
		_stop("TIMEOUT: no answer to the write of 0000");
	}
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
	cpu_frt_init(CPU_FRT_CLOCK_DIV_32);
	for (uint32_t r = 0; r < REGS; r++) {
		for (uint32_t s = 0; s < STEPS; s++) {
			_marks[r][s] = '.';
		}
	}

	smpc_smc_sndoff_call();
	for (uint32_t off = SCSP_MPRO; off < SCSP_MPRO_END; off += 2) {
		*(volatile uint16_t *)SCSP(off) = 0;
	}
	*(volatile uint16_t *)SCSP(SCSP_COMMON) = SCSP_MEM4MB;

	const uint16_t *src = (const uint16_t *)(const void *)scsp_410_probe_m68k;
	const uint16_t * const end = (const uint16_t *)(const void *)scsp_410_probe_m68k_end;
	volatile uint16_t *dst = &SOUND_WORD(0);

	while (src < end) {
		*dst++ = *src++;
	}
	for (uint32_t w = 0; w <= S4_M_RESULT; w++) {
		MAILBOX(w) = 0;
	}
	smpc_smc_sndon_call();
	if (!_wait(S4_M_ALIVE, S4_ALIVE)) {
		_stop("TIMEOUT: the 68000 never started");
	}

	for (uint32_t r = 0; r < REGS; r++) {
		for (uint32_t s = 0; s < STEPS; s++) {
			_step(r, s);
		}
	}
	smpc_smc_sndoff_call();

	static char done[40];

	snprintf(done, sizeof(done), "COMPLETE: %lu read other than 0", (unsigned long)_odd);
	printf("s410: end %lu\n", (unsigned long)_odd);
	_screen(done);
	for (;;) {
		vdp2_sync();
		vdp2_sync_wait();
	}
}
