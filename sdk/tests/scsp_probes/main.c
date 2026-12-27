/**
 *    Name:         main.c
 *    Description:  The sound probes' disc: which sample FM reads from the sound stack (cheviman/saturn-chevoz#113),
 *                  whether a slot's step keeps all of FNS under a negative OCT (#336), what the SCSP's internal DMA
 *                  costs the 68000 (#230) and what EXTS reads with the CD playing (#340). Five pages, one every 8 s,
 *                  and every row over the SCI.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The FM and pitch pages record the slots' outputs with the DSP: each channel's slot goes to a MIXS, and the DSP's
 *    program writes each MIXS to its own ring every sample, so two channels' words at the same offset are of the same
 *    sample (ST-077-R2 p. 30-33, 107).
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include <janus.h>

#include "scsp_probes.h"
#include "../../sound/slot.h"
#include "../m68k_timing/m68k_timing.h"

// slot.h's registers, from the SH-2's side.
#undef SCSP_REG
#define SCSP_REG(off)		(*(volatile uint16_t *)SCSP(off))
#define SOUND_WORD(a)		(*(volatile uint16_t *)(0x25A00000UL + (a)))
#define RESULT(w)		SOUND_WORD(SP_RESULTS + 2 * (uint32_t)(w))

extern const uint8_t sp_dma68k_m68k[];
extern const uint8_t sp_dma68k_m68k_end[];
extern const uint8_t sp_exts68k_m68k[];
extern const uint8_t sp_exts68k_m68k_end[];

#define COMMON_MEM4MB		(1 << 9)
#define COMMON_MVOL_MAX		0xF
#define COMMON_RING		0x402
#define MCIPD			0x42C
#define MCIRE			0x42E
#define DSP_COEF		0x700
#define DSP_MADRS		0x780
#define DSP_MPRO		0x800
#define DSP_MPRO_END		0xC00

// The sounds, and the DSP's ring: RBL 0, 8 K words, a channel every RING_SPACING of them.
#define MOD_WAVE		0x10000UL	// a ramp of 256 samples, 256 a sample: its value tells the sample
#define CARRIER_WAVE		0x11000UL	// sample k is (k - 512) * 32: the value tells the FM shift
#define PITCH_WAVE		0x14000UL	// sample k is k * 8 over 8192: the value tells the position
#define RING			0x40000UL
#define RING_WORDS		8192
#define RING_SPACING		1024
// A ring word nothing wrote: no slot here gives an odd value.
#define RING_EMPTY		0x0001

#define PAGE_FIELDS		480
#define MOD_SLOT		16
#define CARRIER_MDL		9	// the shift is the modulator's sample >> 6 (p. 68): 4 samples a ramp step
#define LAG_NONE		(-99)
#define PITCH_CHANNELS		5
#define PITCH_FIELDS		180

static const uint16_t _pitch_fns[PITCH_CHANNELS] = { 0x200, 0x200, 0x201, 0x203, 0x204 };

static struct {
	int8_t lag[3];		// no FM (control), the code of generation 0, of generation 1
	uint8_t odd[3];		// pairs that don't give that lag
} _fm[32];
static int32_t _pitch[2][PITCH_CHANNELS];
static uint16_t _exts_m68k[2][SP_EXTS_WORDS];
static uint16_t _exts_sh2[2][SP_EXTS_WORDS];
static int16_t _exts_dsp[2][2][2];
static uint16_t _dma[512];
static int32_t _cd_status;
// The 68000 programs that didn't say done: their pages' figures are then nothing.
static bool _dma_done;
static bool _exts_done[2];

static void
_show(void)
{
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

static void
_fields(uint32_t n)
{
	while (n-- != 0) {
		vdp2_sync();
		vdp2_sync_wait();
	}
}

static void
_samples(uint32_t n)
{
	while (n-- != 0) {
		SCSP_REG(MCIRE) = SCSP_INT_SAMPLE;
		while (!(SCSP_REG(MCIPD) & SCSP_INT_SAMPLE)) {
		}
	}
}

static void
_dsp_clear(void)
{
	for (uint32_t off = DSP_MPRO; off < DSP_MPRO_END; off += 2) {
		SCSP_REG(off) = 0;
	}
}

static void
_keys(void)
{
	SCSP_SLOT_REG(0, SCSP_SLOT_CONTROL) |= SCSP_KYONEX;
}

// Every slot keyed off, silent and with its release over.
static void
_slots_clear(void)
{
	for (uint32_t n = 0; n < SCSP_SLOT_COUNT; n++) {
		SCSP_SLOT_REG(n, SCSP_SLOT_CONTROL) = 0;
		SCSP_SLOT_REG(n, SCSP_SLOT_EG_RELEASE) = SCSP_EG_FASTEST;
		SCSP_SLOT_REG(n, SCSP_SLOT_DIRECT) = 0;
		SCSP_SLOT_REG(n, SCSP_SLOT_DSP_SEND) = 0;
		SCSP_SLOT_REG(n, SCSP_SLOT_MOD) = 0;
	}
	_keys();
	_samples(1024);
}

// A slot's registers, looping wave from 0 to lea, at full level, sent to the DSP's input ch alone; keyed by the next
// _keys().
static void
_slot_set(uint32_t n, uint32_t wave, uint32_t lea, uint16_t pitch, uint16_t mod, uint32_t ch)
{
	SCSP_SLOT_REG(n, SCSP_SLOT_SA_LO) = (uint16_t)wave;
	SCSP_SLOT_REG(n, SCSP_SLOT_LSA) = 0;
	SCSP_SLOT_REG(n, SCSP_SLOT_LEA) = (uint16_t)lea;
	SCSP_SLOT_REG(n, SCSP_SLOT_EG_ATTACK) = SCSP_EG_FASTEST;
	SCSP_SLOT_REG(n, SCSP_SLOT_EG_RELEASE) = SCSP_EG_FASTEST;
	SCSP_SLOT_REG(n, SCSP_SLOT_LEVEL) = 0;
	SCSP_SLOT_REG(n, SCSP_SLOT_MOD) = mod;
	SCSP_SLOT_REG(n, SCSP_SLOT_PITCH) = pitch;
	SCSP_SLOT_REG(n, SCSP_SLOT_LFO) = 0;
	SCSP_SLOT_REG(n, SCSP_SLOT_DSP_SEND) = (uint16_t)((ch << SCSP_ISEL_SHIFT) | SCSP_IMXL_MASK);
	SCSP_SLOT_REG(n, SCSP_SLOT_CONTROL) = (uint16_t)(SCSP_KYONB | (SCSP_LPCTL_NORMAL << SCSP_LPCTL_SHIFT) |
	    ((wave >> 16) & SCSP_SA_HI_MASK));
}

// Records channels inputs from IRA ira0 up, for `samples` samples: step 2k takes input k times COEF 0 (+4095/4096,
// ZERO as the other operand), step 2k+1 writes it to the ring at MADRS k, its 16 upper bits (NOFL). A step's fields
// (p. 107): word 1 XSEL (bit 15), YSEL (14-13, 1: COEF), IRA (11-6); word 2 MWT (bit 14), ZERO (bit 1); word 3
// NOFL (bit 8), MASA (6-2).
static void
_record(uint32_t channels, uint32_t ira0, uint32_t samples)
{
	_dsp_clear();
	for (uint32_t i = 0; i < RING_WORDS; i++) {
		SOUND_WORD(RING + 2 * i) = RING_EMPTY;
	}
	SCSP_REG(COMMON_RING) = (uint16_t)(RING >> 13);
	SCSP_REG(DSP_COEF) = 0x0FFF << 3;
	for (uint32_t k = 0; k < channels; k++) {
		SCSP_REG(DSP_MADRS + 2 * k) = (uint16_t)(k * RING_SPACING);
	}
	for (uint32_t k = 0; k < channels; k++) {
		const uint32_t step = DSP_MPRO + 16 * k;

		SCSP_REG(step + 2) = (uint16_t)((1U << 15) | (1U << 13) | ((ira0 + k) << 6));
		SCSP_REG(step + 4) = 1U << 1;
		SCSP_REG(step + 8 + 4) = 1U << 14;
		SCSP_REG(step + 8 + 6) = (uint16_t)((1U << 8) | (k << 2));
	}
	_samples(samples);
	// The writes off first, so the ring stops whole.
	for (uint32_t k = 0; k < channels; k++) {
		SCSP_REG(DSP_MPRO + 16 * k + 8 + 4) = 0;
	}
	_samples(2);
}

static uint16_t
_ring(uint32_t channel, uint32_t at)
{
	return SOUND_WORD(RING + 2 * ((channel * RING_SPACING + at) & (RING_WORDS - 1)));
}

// The DSP's product is the input times 4095/4096: the input back.
static int32_t
_input(uint16_t word)
{
	const int32_t v = (int16_t)word;

	return v + ((v >= 0) ? (v + 2047) / 4095 : -((-v + 2047) / 4095));
}

// The lag between the modulator's sample of each sample (channel 1) and the one channel 0 gives (the ramp itself for
// the control, twice the shifted wave for FM): the most frequent, in samples, and how many pairs differ.
static void
_lag(uint32_t n, uint32_t which)
{
	uint8_t count[256] = { 0 };
	uint32_t pairs = 0;

	for (uint32_t i = 0; i < RING_WORDS; i++) {
		const uint16_t a = _ring(0, i);
		const uint16_t b = _ring(1, i);

		if ((a == RING_EMPTY) || (b == RING_EMPTY)) {
			continue;
		}
		const int32_t used = (which == 0) ? _input(a) : 2 * _input(a);
		const uint32_t lag = ((uint32_t)(_input(b) - used + 128) >> 8) & 0xFF;

		if (count[lag] != 255) {
			count[lag]++;
		}
		pairs++;
	}

	uint32_t best = 0;

	for (uint32_t l = 1; l < 256; l++) {
		if (count[l] > count[best]) {
			best = l;
		}
	}
	_fm[n].lag[which] = (pairs != 0) ? (int8_t)best : LAG_NONE;
	_fm[n].odd[which] = (uint8_t)((pairs - count[best] > 99) ? 99 : (pairs - count[best]));
}

static void
_fm_run(void)
{
	for (uint32_t i = 0; i <= 256; i++) {
		SOUND_WORD(MOD_WAVE + 2 * i) = (uint16_t)(((i & 255) << 8) - 32768);
	}
	for (uint32_t i = 0; i < 1028; i++) {
		SOUND_WORD(CARRIER_WAVE + 2 * i) = (uint16_t)(((int32_t)i - 512) * 32);
	}

	for (uint32_t n = 0; n < SCSP_SLOT_COUNT; n++) {
		if (n == MOD_SLOT) {
			continue;
		}
		const uint32_t relative = (MOD_SLOT - n) & 31;

		for (uint32_t which = 0; which < 3; which++) {
			_slots_clear();
			_slot_set(MOD_SLOT, MOD_WAVE, 256, 0, 0, 1);
			if (which == 0) {
				_slot_set(n, MOD_WAVE, 256, 0, 0, 0);
			} else {
				// MDL, MDXSL and MDYSL both the modulator: the average of one sample with itself (p. 68).
				const uint32_t code = relative | ((which - 1) << 5);

				// OCT -8: the carrier stays at its start, 1/256 of a sample a sample.
				_slot_set(n, CARRIER_WAVE + 1024, 1, 8 << SCSP_OCT_SHIFT,
				    (uint16_t)((CARRIER_MDL << 12) | (code << 6) | code), 0);
			}
			_keys();
			_samples(32);
			_record(2, 0x20, 48);
			_lag(n, which);
		}
	}
	_slots_clear();
}

static void
_pitch_run(void)
{
	for (uint32_t i = 0; i <= 8192; i++) {
		SOUND_WORD(PITCH_WAVE + 2 * i) = (uint16_t)((i & 8191) << 3);
	}
	_slots_clear();
	for (uint32_t k = 0; k < PITCH_CHANNELS; k++) {
		// OCT -2 (1110B) and FNS (p. 73).
		_slot_set(k, PITCH_WAVE, 8192, (uint16_t)((0xE << SCSP_OCT_SHIFT) | _pitch_fns[k]), 0, k);
	}
	_keys();
	for (uint32_t row = 0; row < 2; row++) {
		_fields(PITCH_FIELDS);
		_record(PITCH_CHANNELS, 0x20, 16);

		uint32_t at = 0;

		// A sample every channel wrote, and the one before it (at the address above: the ring's addresses go down a
		// sample) a few units off: not at the ramp's jump from 7FFFH to 8000H, where the interpolation is of its ends.
		for (uint32_t i = 0; i < RING_WORDS; i++) {
			bool good = true;

			for (uint32_t k = 0; k < PITCH_CHANNELS; k++) {
				const uint16_t now = _ring(k, i);
				const uint16_t before = _ring(k, i + 1);

				good = good && (now != RING_EMPTY) && (before != RING_EMPTY) && (abs((int16_t)(now - before)) <= 8);
			}
			if (good) {
				at = i;
				break;
			}
		}
		const int32_t base = (uint16_t)_input(_ring(0, at));

		for (uint32_t k = 0; k < PITCH_CHANNELS; k++) {
			const int32_t d = (uint16_t)_input(_ring(k, at)) - base;

			// The difference in samples of the ramp, -4096 to 4095.
			_pitch[row][k] = (((d + 4) >> 3) + 4096 & 8191) - 4096;
		}
	}
	_slots_clear();
}

static void
_program(const uint8_t *from, const uint8_t *end)
{
	const uint16_t *src = (const uint16_t *)(const void *)from;
	volatile uint16_t *dst = (volatile uint16_t *)&SOUND_WORD(0);

	while (src < (const uint16_t *)(const void *)end) {
		*dst++ = *src++;
	}
}

// Runs a 68000 program from reset until it says done, without touching sound RAM for `first` fields and then once a
// second.
static bool
_m68k_run(const uint8_t *from, const uint8_t *end, uint32_t first)
{
	smpc_smc_sndoff_call();
	_program(from, end);
	RESULT(SP_W_MAGIC) = 0;
	RESULT(SP_W_STATE) = 0;
	smpc_smc_sndon_call();
	_fields(first);
	for (uint32_t tries = 0; (tries < 30) && (RESULT(SP_W_STATE) != SP_STATE_DONE); tries++) {
		_fields(60);
	}

	const bool done = (RESULT(SP_W_STATE) == SP_STATE_DONE);

	smpc_smc_sndoff_call();

	return done;
}

static void
_exts_run(uint32_t playing)
{
	// The CD's sound to the outputs through slots 16 and 17's EFSDL and EFPAN (p. 86-87), heard, so a silent run is
	// seen to be one.
	SCSP_SLOT_REG(16, SCSP_SLOT_DIRECT) = (7 << SCSP_EFSDL_SHIFT) | 0x1F;
	SCSP_SLOT_REG(17, SCSP_SLOT_DIRECT) = (7 << SCSP_EFSDL_SHIFT) | 0x0F;

	_exts_done[playing] = _m68k_run(sp_exts68k_m68k, sp_exts68k_m68k_end, 30);
	if (_exts_done[playing]) {
		for (uint32_t i = 0; i < SP_EXTS_WORDS; i++) {
			_exts_m68k[playing][i] = RESULT(SP_W_EXTS(i));
		}
	}

	static const uint16_t regs[3] = { 0xEE0, 0xEE2, SP_EXTS_CONTROL_REG };

	for (uint32_t r = 0; r < 3; r++) {
		int16_t least = 32767;
		int16_t most = -32768;

		for (uint32_t i = 0; i < SP_EXTS_READS; i++) {
			const int16_t v = (int16_t)SCSP_REG(regs[r]);

			least = (v < least) ? v : least;
			most = (v > most) ? v : most;
		}
		_exts_sh2[playing][2 * r] = (uint16_t)least;
		_exts_sh2[playing][2 * r + 1] = (uint16_t)most;
	}

	// The control that the sound reaches the SCSP at all: the DSP reads EXTS (IRA 30H, 31H, p. 33).
	// Fewer samples than RING_SPACING, or a channel would write over the next.
	_record(2, 0x30, 500);
	for (uint32_t ch = 0; ch < 2; ch++) {
		int16_t least = 32767;
		int16_t most = -32768;

		for (uint32_t i = 0; i < RING_WORDS; i++) {
			// An offset both channels wrote: elsewhere the other one's words would be taken for this one's.
			if ((_ring(0, i) != RING_EMPTY) && (_ring(1, i) != RING_EMPTY)) {
				const int16_t v = (int16_t)_input(_ring(ch, i));

				least = (v < least) ? v : least;
				most = (v > most) ? v : most;
			}
		}
		_exts_dsp[playing][ch][0] = least;
		_exts_dsp[playing][ch][1] = most;
	}
	_dsp_clear();
}

static uint32_t
_long(uint32_t w)
{
	return ((uint32_t)_dma[w] << 16) | _dma[w + 1];
}

static void
_print_lag(uint32_t n, uint32_t which)
{
	if (_fm[n].lag[which] == LAG_NONE) {
		dbgio_printf("  --");
	} else {
		dbgio_printf("%3d%c", _fm[n].lag[which], (_fm[n].odd[which] != 0) ? '?' : ' ');
	}
}

static void
_page_fm(void)
{
	dbgio_printf("\x1b[2J\x1b[1;1HA1 FM lag (#113) modulator slot 16\n");
	dbgio_printf("c=carrier, r=16-c. ctl: no FM\n");
	dbgio_printf("a: MDXSL=r  b: MDXSL=r+20H\n");
	dbgio_printf("c  r  ctl   a   b  c  r  ctl   a   b\n");
	for (uint32_t row = 0; row < 16; row++) {
		for (uint32_t col = 0; col < 2; col++) {
			const uint32_t n = row + 16 * col;

			if (n == MOD_SLOT) {
				dbgio_printf("%-20s", "16 mod");
				continue;
			}
			dbgio_printf("%2lu %02lX", (unsigned long)n, (unsigned long)((MOD_SLOT - n) & 31));
			_print_lag(n, 0);
			_print_lag(n, 1);
			_print_lag(n, 2);
			dbgio_printf("  ");
		}
		dbgio_printf("\n");
	}
}

static void
_page_pitch(void)
{
	dbgio_printf("\x1b[2J\x1b[1;1HA2 OCT -2 FNS (#336)\n");
	dbgio_printf("samples ahead of the FNS 200H slot\n\n");
	dbgio_printf("FNS    200(ctl)  201   203   204\n");
	for (uint32_t row = 0; row < 2; row++) {
		dbgio_printf("%lu s  %6ld %6ld %5ld %5ld\n", (unsigned long)(3 * (row + 1)), (long)_pitch[row][1],
		    (long)_pitch[row][2], (long)_pitch[row][3], (long)_pitch[row][4]);
	}
	dbgio_printf("\nall of FNS kept: 201 and 203 are 1/4\nand 3/4 of 204. 2 low bits lost: 0 0.\n");
}

// Hundredths of a 68000 cycle a transfer adds to a round.
static int32_t
_dma_cost(uint32_t c)
{
	const uint32_t with = _long(SP_W_CASE(c, SP_C_ROUNDS_DMA));
	const uint32_t without = _long(SP_W_CASE(c, SP_C_ROUNDS_NONE));

	if ((with == 0) || (without == 0)) {
		return 0;
	}

	return (int32_t)((uint64_t)SP_DMA_WINDOW_CYCLES * 100 / with) -
	    (int32_t)((uint64_t)SP_DMA_WINDOW_CYCLES * 100 / without);
}

static void
_page_dma(void)
{
	static const uint16_t words[SP_DMA_CASES] = { 16, 128, 512, 2047, 16, 128, 512, 640 };

	dbgio_printf("\x1b[2J\x1b[1;1HA3 SCSP DMA and the 68000 (#230)\n");
	if (!_dma_done) {
		dbgio_printf("68000 NOT DONE\n");
	}
	dbgio_printf("dir words  cycles  stuck polls\n");
	for (uint32_t c = 0; c < SP_DMA_CASES; c++) {
		const int32_t cost = _dma_cost(c);

		dbgio_printf(" %u  %5u %8ld %6u %5u\n", (c < SP_DMA_LENGTHS) ? 1U : 0U, words[c], (long)(cost / 100),
		    _dma[SP_W_CASE(c, SP_C_STUCK)], _dma[SP_W_CASE(c, SP_C_POLLS)]);
	}
	dbgio_printf("cycles: lost a transfer. polls: of DEXE\nin %u transfers, until it reads 0\n\n", SP_DMA_TRIALS);
	dbgio_printf("loop passes in sample n after a start,\n%u starts, 2047 words\n", SP_ONSET_TRIALS);
	dbgio_printf("           1st    2nd    3rd\n");
	for (uint32_t dma = 0; dma < 2; dma++) {
		dbgio_printf("%-6s %7lu%7lu%7lu\n", dma ? "DMA" : "no DMA", (unsigned long)_long(SP_W_ONSET(dma, 0)),
		    (unsigned long)_long(SP_W_ONSET(dma, 1)), (unsigned long)_long(SP_W_ONSET(dma, 2)));
	}
}

// Hundredths of a cycle an instruction, as m68k_timing shows them.
static uint32_t
_cycles(uint32_t phase, uint32_t k)
{
	const uint32_t empty = _long(SP_W_KERNEL(phase, 0));
	const uint32_t count = _long(SP_W_KERNEL(phase, k));

	if ((empty == 0) || (count == 0)) {
		return 0;
	}

	return (MT_WINDOW_CYCLES * 100 / count - MT_WINDOW_CYCLES * 100 / empty + MT_OPS / 2) / MT_OPS;
}

static const char * const _kernels[6] = {
	"", "register move (4)", "RAM read (8)", "RAM write (8)", "reg read (8)", "reg write (8)"
};

static void
_page_waits(void)
{
	dbgio_printf("\x1b[2J\x1b[1;1HA4 68000 cycles an instruction\n");
	dbgio_printf("(#219's DSP case, with #230)\n\n");
	if (!_dma_done) {
		dbgio_printf("68000 NOT DONE\n");
	}
	dbgio_printf("instruction            idle  32+DSP\n");
	for (uint32_t k = 1; k < 6; k++) {
		const uint32_t idle = _cycles(0, k);
		const uint32_t busy = _cycles(1, k);

		dbgio_printf("%-20s %3lu.%02lu %3lu.%02lu\n", _kernels[k], (unsigned long)(idle / 100),
		    (unsigned long)(idle % 100), (unsigned long)(busy / 100), (unsigned long)(busy % 100));
	}
	dbgio_printf("\nDSP: a sound RAM read every odd step\n");
}

static void
_exts_row(const char *who, const uint16_t *w)
{
	dbgio_printf("%-4s %04X %04X  %04X %04X  %04X %04X\n", who, w[0], w[1], w[2], w[3], w[4], w[5]);
}

static void
_page_exts(void)
{
	dbgio_printf("\x1b[2J\x1b[1;1HA5 EXTS (#340)  least and most\n\n");
	dbgio_printf("     $EE0       $EE2       ctl=%04X\n", SP_EXTS_CONTROL);
	for (uint32_t playing = 0; playing < 2; playing++) {
		dbgio_printf("\n%s\n", playing ? "CD PLAYING (L 2000, R 1000 square)" : "CD silent");
		_exts_row("68k", _exts_m68k[playing]);
		_exts_row("sh2", _exts_sh2[playing]);
		dbgio_printf("dsp  %04X %04X  %04X %04X\n", (uint16_t)_exts_dsp[playing][0][0],
		    (uint16_t)_exts_dsp[playing][0][1], (uint16_t)_exts_dsp[playing][1][0],
		    (uint16_t)_exts_dsp[playing][1][1]);
	}
	dbgio_printf("\ncd play returned %ld\n", (long)_cd_status);
	if (!_exts_done[0] || !_exts_done[1]) {
		dbgio_printf("68000 NOT DONE\n");
	}
}

static void
_report(void)
{
	for (uint32_t n = 0; n < SCSP_SLOT_COUNT; n++) {
		if (n != MOD_SLOT) {
			printf("sp fm: %lu %d %u %d %u %d %u\n", (unsigned long)n, _fm[n].lag[0], _fm[n].odd[0],
			    _fm[n].lag[1], _fm[n].odd[1], _fm[n].lag[2], _fm[n].odd[2]);
		}
	}
	for (uint32_t row = 0; row < 2; row++) {
		printf("sp pitch: %lu %ld %ld %ld %ld\n", (unsigned long)row, (long)_pitch[row][1], (long)_pitch[row][2],
		    (long)_pitch[row][3], (long)_pitch[row][4]);
	}
	for (uint32_t c = 0; c < SP_DMA_CASES; c++) {
		printf("sp dma: %lu %ld %u %u %lu %lu\n", (unsigned long)c, (long)_dma_cost(c),
		    _dma[SP_W_CASE(c, SP_C_STUCK)], _dma[SP_W_CASE(c, SP_C_POLLS)],
		    (unsigned long)_long(SP_W_CASE(c, SP_C_ROUNDS_DMA)),
		    (unsigned long)_long(SP_W_CASE(c, SP_C_ROUNDS_NONE)));
	}
	for (uint32_t dma = 0; dma < 2; dma++) {
		printf("sp onset: %lu %lu %lu %lu\n", (unsigned long)dma, (unsigned long)_long(SP_W_ONSET(dma, 0)),
		    (unsigned long)_long(SP_W_ONSET(dma, 1)), (unsigned long)_long(SP_W_ONSET(dma, 2)));
	}
	for (uint32_t k = 1; k < 6; k++) {
		printf("sp wait: %lu %lu %lu\n", (unsigned long)k, (unsigned long)_cycles(0, k),
		    (unsigned long)_cycles(1, k));
	}
	for (uint32_t playing = 0; playing < 2; playing++) {
		const uint16_t *m = _exts_m68k[playing];
		const uint16_t *s = _exts_sh2[playing];

		printf("sp exts68k: %lu %04X %04X %04X %04X %04X %04X\n", (unsigned long)playing, m[0], m[1], m[2], m[3],
		    m[4], m[5]);
		printf("sp extssh2: %lu %04X %04X %04X %04X %04X %04X\n", (unsigned long)playing, s[0], s[1], s[2], s[3],
		    s[4], s[5]);
		printf("sp extsdsp: %lu %d %d %d %d\n", (unsigned long)playing, _exts_dsp[playing][0][0],
		    _exts_dsp[playing][0][1], _exts_dsp[playing][1][0], _exts_dsp[playing][1][1]);
	}
	printf("sp done: %u %u %u\n", _dma_done, _exts_done[0], _exts_done[1]);
	printf("sp end: %ld\n", (long)_cd_status);
}

static void
_progress(const char *what)
{
	dbgio_printf("\x1b[2J\x1b[1;1Hscsp_probes 0.1.0\n\n%s...\n", what);
	_show();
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
	smpc_smc_sndoff_call();
	_dsp_clear();
	SCSP_REG(SCSP_COMMON_CONTROL) = COMMON_MEM4MB | COMMON_MVOL_MAX;

	_progress("FM, 10 s");
	_fm_run();
	_progress("pitch, 6 s");
	_pitch_run();
	_progress("DMA and 68000 waits, 15 s");
	_dma_done = _m68k_run(sp_dma68k_m68k, sp_dma68k_m68k_end, 900);
	if (_dma_done) {
		for (uint32_t w = 0; w < SP_W_KERNEL(2, 0); w++) {
			_dma[w] = RESULT(w);
		}
	}
	// The DMA program left slots and a DSP program on.
	_dsp_clear();
	_slots_clear();

	_progress("EXTS, CD silent");
	_exts_run(0);
	_progress("EXTS, CD playing");
	cd_block_init();
	_cd_status = cd_block_cdda_play(CD_BLOCK_CDDA_TRACK_FIRST, CD_BLOCK_CDDA_TRACK_FIRST,
	    CD_BLOCK_CDDA_REPEAT_FOREVER);
	_fields(240);
	_exts_run(1);

	_report();
	while (true) {
		_page_fm();
		_show();
		_fields(PAGE_FIELDS);
		_page_pitch();
		_show();
		_fields(PAGE_FIELDS);
		_page_dma();
		_show();
		_fields(PAGE_FIELDS);
		_page_waits();
		_show();
		_fields(PAGE_FIELDS);
		_page_exts();
		_show();
		_fields(PAGE_FIELDS);
	}
}
