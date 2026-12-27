/**
 *    Name:         main.c
 *    Description:  The CD drive timing disc (cheviman/saturn-chevoz#330, cheviman/saturn-chevoz#333), for a SAROO and
 *                  for the console's own drive with the disc burned:
 *                  1. The time from a command's CR4 write to CMOK, by the FRT, for Get CD Status, Get Sector Number,
 *                     Set Sector Length, Get Sector Data and End Data Transfer, with the drive paused and while it
 *                     plays: the least, median and most of 64, in microseconds.
 *                  2. The time from a Play of one sector to CSCT, the same Play after pauses of 0.1 to 3 s, after Auth
 *                     Device, and from a pause at the data track's end back 1147 and 4139 sectors, in milliseconds.
 *                  3. The times between SCDQ's sets (cheviman/saturn-chevoz#331): over 500 ms paused, 500 ms playing,
 *                     and from a pause through a Play 2813 sectors ahead until it ends: how many, and the least and the
 *                     most between two, in microseconds.
 *                  The disc holds a filler file so the data track is long enough. Interrupts are masked while a time is
 *                  taken.
 *    Version:      0.2.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#define VERSION			"cd_drive_timing 0.2.0"

// The host registers (spec/cdblock/interface.md 1).
#define REG16(a)		(*(volatile uint16_t *)(a))
#define DTR			REG16(0x25818000UL)
#define HIRQ			REG16(0x25890008UL)
#define CR(i)			REG16(0x25890018UL + 4 * (i))
#define HIRQ_CMOK		0x0001
#define HIRQ_DRDY		0x0002
#define HIRQ_CSCT		0x0004
#define HIRQ_PEND		0x0010
#define HIRQ_ESEL		0x0040
#define HIRQ_EHST		0x0080
#define HIRQ_EFLS		0x0200
#define HIRQ_SCDQ		0x0400

// The FRT at phi/32, 26.874 MHz (NTSC, 320 modes): 26874100 / 32 ticks a second.
#define TICKS_PER_S		839816UL
#define TICKS_PER_MS		840UL
#define TIMEOUT_TICKS		(10UL * TICKS_PER_S)

#define SAMPLES			64
#define COMMANDS		5
#define PAUSES			6
#define PLAY_FAD		1000
#define PLAY_LONG		3000

static const char * const _command_names[COMMANDS] = { "00 status", "51 number", "60 length", "61 get", "06 end" };
static const uint32_t _pause_ms[PAUSES] = { 100, 500, 1000, 1500, 2000, 3000 };

typedef struct spread {
	uint32_t least;
	uint32_t median;
	uint32_t most;
} spread_t;

// SCDQ's sets: how many, and the least and most ticks between two.
typedef struct scdq {
	uint32_t count;
	uint32_t least;
	uint32_t most;
} scdq_t;

static scdq_t _scdq[3];
static spread_t _latency[2][COMMANDS];
static uint32_t _after_pause[PAUSES];
static uint32_t _after_auth;
static uint32_t _from_end[2][2];
static uint32_t _timeouts;
static uint32_t _ticks;
static uint16_t _frt_last;

static uint32_t
_now(void)
{
	const uint16_t count = cpu_frt_count_get();

	_ticks += (uint16_t)(count - _frt_last);
	_frt_last = count;

	return _ticks;
}

static void
_pause(uint32_t ms)
{
	const uint32_t from = _now();

	while ((_now() - from) < (ms * TICKS_PER_MS)) {
	}
}

// Ticks from `from` until the HIRQ bits are all set, or the timeout.
static uint32_t
_wait(uint16_t bits, uint32_t from)
{
	while ((HIRQ & bits) != bits) {
		if ((_now() - from) >= TIMEOUT_TICKS) {
			_timeouts++;
			break;
		}
	}

	return _now() - from;
}

static void
_clear(uint16_t bits)
{
	HIRQ = (uint16_t)~bits;
}

// A command: the ticks from the CR4 write (with the three before it) to CMOK. The answer is read after.
static uint32_t
_command(uint16_t a, uint16_t b, uint16_t c, uint16_t d)
{
	_clear(HIRQ_CMOK);

	const uint32_t from = _now();

	CR(0) = a;
	CR(1) = b;
	CR(2) = c;
	CR(3) = d;

	const uint32_t ticks = _wait(HIRQ_CMOK, from);

	(void)CR(0);
	(void)CR(1);
	(void)CR(2);
	(void)CR(3);

	return ticks;
}

static void
_buffer_empty(void)
{
	_clear(HIRQ_ESEL);
	(void)_command(0x4800, 0, 0, 0);
	(void)_wait(HIRQ_ESEL, _now());
}

static void
_play(uint32_t fad, uint32_t sectors)
{
	(void)_command((uint16_t)(0x1080 | (fad >> 16)), (uint16_t)fad, (uint16_t)(0x0080 | (sectors >> 16)),
	    (uint16_t)sectors);
}

// The drive paused at the end of a play of `sectors` at `fad`.
static void
_play_to_pause(uint32_t fad, uint32_t sectors)
{
	_buffer_empty();
	_clear(HIRQ_PEND);
	_play(fad, sectors);
	(void)_wait(HIRQ_PEND, _now());
}

// Milliseconds, in tenths, from a Play of one sector's CR4 write to CSCT.
static uint32_t
_first_sector(uint32_t fad)
{
	_buffer_empty();
	_clear(HIRQ_CSCT | HIRQ_PEND);

	const uint32_t from = _now();

	_play(fad, 1);

	const uint32_t ticks = _wait(HIRQ_CSCT, from);

	(void)_wait(HIRQ_PEND, _now());

	return (uint32_t)(((uint64_t)ticks * 10000) / TICKS_PER_S);
}

static void
_spread(uint32_t *values, spread_t *out)
{
	for (uint32_t i = 1; i < SAMPLES; i++) {
		const uint32_t v = values[i];
		uint32_t j = i;

		for (; (j > 0) && (values[j - 1] > v); j--) {
			values[j] = values[j - 1];
		}
		values[j] = v;
	}
	// Microseconds: a tick is 1.19 of them.
	out->least = (uint32_t)(((uint64_t)values[0] * 1000000) / TICKS_PER_S);
	out->median = (uint32_t)(((uint64_t)values[SAMPLES / 2] * 1000000) / TICKS_PER_S);
	out->most = (uint32_t)(((uint64_t)values[SAMPLES - 1] * 1000000) / TICKS_PER_S);
}

static void
_latencies(uint32_t playing)
{
	static uint32_t values[COMMANDS][SAMPLES];

	// A few sectors in the buffer for Get Sector Data.
	_play_to_pause(PLAY_FAD, 8);

	for (uint32_t i = 0; i < SAMPLES; i++) {
		if (playing && ((i % 8) == 0)) {
			// Anew each eight samples, so the drive is in the middle of a play, not at its end.
			// The buffer emptied too: a full one pauses the drive 1.3 s into a play.
			_buffer_empty();
			_play(PLAY_FAD, PLAY_LONG);
			_pause(150);
		}
		values[0][i] = _command(0x0000, 0, 0, 0);
		values[1][i] = _command(0x5100, 0, 0, 0);
		values[2][i] = _command(0x6000, 0xFF00, 0, 0);
		_clear(HIRQ_DRDY | HIRQ_EHST);
		values[3][i] = _command(0x6100, 0, 0, 1);
		(void)_wait(HIRQ_DRDY, _now());
		values[4][i] = _command(0x0600, 0, 0, 0);
		(void)_wait(HIRQ_EHST, _now());
		// The samples at different points of the sector period.
		_pause(1 + (i % 7));
	}
	for (uint32_t c = 0; c < COMMANDS; c++) {
		_spread(values[c], &_latency[playing][c]);
	}
}

// SCDQ watched until `ms` pass, or until `bits` are set when they are not 0.
static void
_scdq_watch(scdq_t *out, uint32_t ms, uint16_t bits)
{
	const uint32_t from = _now();
	const uint32_t limit = ms * TICKS_PER_MS;
	uint32_t last = 0;

	out->count = 0;
	out->least = 0xFFFFFFFFUL;
	out->most = 0;
	_clear(HIRQ_SCDQ);
	while ((_now() - from) < limit) {
		if ((HIRQ & HIRQ_SCDQ) != 0) {
			const uint32_t at = _now();

			_clear(HIRQ_SCDQ);
			if (out->count > 0) {
				const uint32_t gap = at - last;

				out->least = (gap < out->least) ? gap : out->least;
				out->most = (gap > out->most) ? gap : out->most;
			}
			last = at;
			out->count++;
		}
		if ((bits != 0) && ((HIRQ & bits) == bits)) {
			break;
		}
	}
	out->least = (out->count > 1) ? (uint32_t)(((uint64_t)out->least * 1000000) / TICKS_PER_S) : 0;
	out->most = (uint32_t)(((uint64_t)out->most * 1000000) / TICKS_PER_S);
}

// The lead-out's FAD from the TOC (entry 101, its low 24 bits).
static uint32_t
_lead_out(void)
{
	static uint16_t toc[204];

	_clear(HIRQ_DRDY | HIRQ_EHST);
	(void)_command(0x0200, 0, 0, 0);
	(void)_wait(HIRQ_DRDY, _now());
	for (uint32_t i = 0; i < 204; i++) {
		toc[i] = DTR;
	}
	(void)_command(0x0600, 0, 0, 0);

	return ((uint32_t)(toc[202] & 0x00FF) << 16) | toc[203];
}

static void
_screen_show(void)
{
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

static void
_ms_row(const char *label, uint32_t tenths)
{
	dbgio_printf("%-18s %5lu.%lu ms\n", label, (unsigned long)(tenths / 10), (unsigned long)(tenths % 10));
	printf("cd_drive_timing: %s %lu\n", label, (unsigned long)tenths);
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}

int
main(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	cpu_frt_init(CPU_FRT_CLOCK_DIV_32);
	_frt_last = cpu_frt_count_get();

	dbgio_printf("\x1b[2J\x1b[1;1H" VERSION "\nrunning, about 30 s...");
	_screen_show();

	const uint8_t cpu_mask = cpu_intc_mask_get();
	const uint32_t scu_mask = scu_ic_mask_get();

	scu_ic_mask_set(SCU_IC_MASK_ALL);
	cpu_intc_mask_set(15);

	// The CD device on filter 0.
	(void)_command(0x3000, 0, 0, 0);
	const uint32_t end = _lead_out() - 1;

	_latencies(0);
	_latencies(1);

	for (uint32_t i = 0; i < PAUSES; i++) {
		_play_to_pause(PLAY_FAD, 1);
		_pause(_pause_ms[i]);
		_after_pause[i] = _first_sector(PLAY_FAD);
	}

	_play_to_pause(PLAY_FAD, 1);
	_clear(HIRQ_EFLS);
	(void)_command(0xE000, 0, 0, 0);
	(void)_wait(HIRQ_EFLS, _now());
	_after_auth = _first_sector(PLAY_FAD);

	for (uint32_t back = 0; back < 2; back++) {
		for (uint32_t longer = 0; longer < 2; longer++) {
			_play_to_pause(end - 1, 1);
			_pause(longer ? 3000 : 100);
			_from_end[back][longer] = _first_sector(end - (back ? 4139 : 1147));
		}
	}

	_play_to_pause(PLAY_FAD, 1);
	_pause(100);
	_scdq_watch(&_scdq[0], 500, 0);
	_buffer_empty();
	_play(PLAY_FAD, PLAY_LONG);
	_pause(200);
	_scdq_watch(&_scdq[1], 500, 0);
	_play_to_pause(PLAY_FAD, 1);
	_pause(100);
	_buffer_empty();
	_clear(HIRQ_PEND);
	_play(PLAY_FAD + 2813, 1);
	_scdq_watch(&_scdq[2], 5000, HIRQ_PEND);

	cpu_intc_mask_set(cpu_mask);
	scu_ic_mask_set(scu_mask);

	dbgio_printf("\x1b[2J\x1b[1;1H" VERSION "  to %lu, t.o. %lu\n", (unsigned long)end, (unsigned long)_timeouts);
	dbgio_printf("us to CMOK  least med most\n");
	printf("cd_drive_timing: end %lu timeouts %lu\n", (unsigned long)end, (unsigned long)_timeouts);
	for (uint32_t playing = 0; playing < 2; playing++) {
		dbgio_printf("%s\n", playing ? "playing" : "paused");
		for (uint32_t c = 0; c < COMMANDS; c++) {
			const spread_t * const s = &_latency[playing][c];

			dbgio_printf(" %-10s %5lu %5lu %5lu\n", _command_names[c], (unsigned long)s->least,
			    (unsigned long)s->median, (unsigned long)s->most);
			printf("cd_drive_timing: %lu %s %lu %lu %lu\n", (unsigned long)playing, _command_names[c],
			    (unsigned long)s->least, (unsigned long)s->median, (unsigned long)s->most);
		}
	}
	for (uint32_t i = 0; i < PAUSES; i++) {
		char label[20];

		(void)snprintf(label, sizeof(label), "pause %lu ms", (unsigned long)_pause_ms[i]);
		_ms_row(label, _after_pause[i]);
	}
	_ms_row("after Auth", _after_auth);
	_ms_row("end-1147 short", _from_end[0][0]);
	_ms_row("end-1147 long", _from_end[0][1]);
	_ms_row("end-4139 short", _from_end[1][0]);
	_ms_row("end-4139 long", _from_end[1][1]);
	for (uint32_t i = 0; i < 3; i++) {
		static const char * const names[3] = { "SCDQ pause", "SCDQ play", "SCDQ seek" };

		dbgio_printf("%-10s %3lu %6lu %6lu\n", names[i], (unsigned long)_scdq[i].count,
		    (unsigned long)_scdq[i].least, (unsigned long)_scdq[i].most);
		printf("cd_drive_timing: %s %lu %lu %lu\n", names[i], (unsigned long)_scdq[i].count,
		    (unsigned long)_scdq[i].least, (unsigned long)_scdq[i].most);
	}
	printf("cd_drive_timing: done\n");
	_screen_show();

	while (true) {
		vdp2_tvmd_vblank_in_next_wait(1);
	}
}
