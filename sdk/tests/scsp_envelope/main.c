/**
 *    Name:         main.c
 *    Description:  The SCSP's envelope rates on a console (#202): slot 0 plays a square wave through every AR, D1R,
 *                  D2R and RR value, 0 to 1FH, one at a time, and the master SH-2 reads its level two ways while it
 *                  sounds: the DSP's mix stack MIXS 0, where the slot sends its output, and the monitor word's low
 *                  bits ($408 bits 6-0). The results go on the screen, a page each 8 s, for a photo, and through
 *                  stdout (the master's SCI).
 *    Version:      0.2.0
 *    Created:      26-11-2026
 *    Modified:     26-11-2026
 *    Author:       Sebastian Toyos
 *
 *    The SCSP User's Manual (ST-077-R2 p. 40-43) says only that rate 00H changes the level by nothing and 1FH by the
 *    most; the time of each rate is what this disc is for. Two readings of the level, on the console itself:
 *
 *    - MIXS: a slot's ISEL picks the mix stack entry its output goes to and IMXL its level, 7H being 0 dB (p. 84,
 *      Table 4.25), and MIXS is in the CPU's map at $E80, its bits 19-4 in the first word (p. 33, Figure 4.7). The
 *      test wave is a square, so every sample's magnitude is the wave's level times the envelope's gain: a read of
 *      MIXS 0 is the envelope. //? That the CPU reads the slots' sum there while the DSP's program is empty (it is
 *      cleared here) is what the first run says: the summary page's reference level is 0 if not. The native emulator
 *      feeds MIXS whether a program is loaded or not (scsp.cpp, #202).
 *    - The monitor word at $408: the manual places MSLC (the slot monitored, written) and CA (its read address) in
 *      it and says nothing of the bits under CA. //? MAME reads the slot's envelope state there (bits 6-5) and its
 *      level's top 5 bits (bits 4-0); nothing of ours confirms it, and the native emulator returns 0 there. The disc
 *      counts the changes of those bits, so a run on the console says whether they move at all.
 *
 *    Time is the SCSP's: timer A counts every sample and requests each 256 (p. 92-94, Tables 4.33 and 4.36), and the
 *    master polls its request in MCIPD and clears it in MCIRE (p. 96-97), so the schedule is in 256-sample ticks
 *    whatever the SH-2's clock. Inside a window an event's time is the FRT's (phi/8) since the window's start, turned
 *    into samples by the window's own FRT count over its ticks; the cycles a sample that gives (about 609 at NTSC
 *    320's 26.8741 MHz) is shown, the same for every test when the polling kept up. The sample bit (MCIPD bit 10) is
 *    not counted: the native emulator sets it once per block of samples, by design (system_bus.cpp, SystemBus::
 *    scspTick), and a first version that counted it ran 2.81 times slow there.
 *
 *    Every test is also heard, after a 2-tick burst on slot 1 four times the test's pitch that starts 9 ticks before
 *    the test's key on, so a recording of the audio output could be cut into its tests. Schedule, after a 5 s
 *    countdown: the start mark (172 ticks of slot 1 at twice the pitch, then 172 of silence), the reference (slot 0
 *    at AR 1FH for REF_TICKS, its MIXS level kept), then each test in order (attack 00-1F, decay 1 00-1F, decay 2
 *    00-1F, release 00-1F): the progress line (a frame or two), GAP_TICKS of silence, the burst, the key on, the
 *    window, and a key off at RR 1FH. A release test keys on at AR 1FH and keys off HOLD_TICKS later: its window
 *    starts at the key off.
 *
 *    The 68000 is stopped (SNDOFF) and the DSP's program cleared, as scsp_sound_init does: nothing else writes the
 *    slots or sound RAM while the disc measures.
 */

#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <math.h>

#include <janus.h>

// --- The SCSP as the SH-2 sees it (SCSP(x) is 0x25B00000 + x, cache-through; sound RAM at 0x25A00000, SCU
// User's Manual Figure 1.5). The slot words and bits are sdk/sound/slot.h's, which names their sources.
#define SCSP_REG(off)			(*(volatile uint16_t *)SCSP(off))
#define SOUND_RAM_WORD(addr)		(*(volatile uint16_t *)(0x25A00000UL + (addr)))

#define SLOT_COUNT			32
#define SLOT_SIZE			0x20
#define SLOT_REG(n, off)		SCSP_REG(SLOT_SIZE * (n) + (off))

#define SLOT_CONTROL			0x00	// KYONEX, KYONB, SBCTL, SSCTL, LPCTL, PCM8B, SA[19:16]
#define SLOT_SA_LO			0x02
#define SLOT_LSA			0x04
#define SLOT_LEA			0x06
#define SLOT_EG_ATTACK			0x08	// D2R 15-11, D1R 10-6, EGHOLD 5, AR 4-0
#define SLOT_EG_RELEASE			0x0A	// LPSLNK 14, KRS 13-10, DL 9-5, RR 4-0
#define SLOT_LEVEL			0x0C	// TL 7-0
#define SLOT_MOD			0x0E
#define SLOT_PITCH			0x10	// OCT 14-11, FNS 9-0
#define SLOT_LFO			0x12
#define SLOT_DSP_SEND			0x14	// ISEL 6-3, IMXL 2-0
#define SLOT_DIRECT			0x16	// DISDL 15-13, DIPAN 12-8, EFSDL 7-5, EFPAN 4-0

#define KYONEX				(1 << 12)
#define KYONB				(1 << 11)
#define LPCTL_NORMAL			(1 << 5)
#define D2R_SHIFT			11
#define D1R_SHIFT			6
#define KRS_SHIFT			10
#define DL_SHIFT			5
#define OCT_SHIFT			11
#define OCT_MASK			0x000F
#define DISDL_FULL			(7 << 13)
// ISEL and IMXL's places in $14 are the native emulator's (ScspEngine::_decodeSlot), as slot.h takes the others;
// IMXL 7H sends at 0 dB (p. 84, Table 4.25), the level one slot alone may use.
#define ISEL_SHIFT			3
#define IMXL_FULL			7
#define TEST_MIXS			0

#define RATE_FASTEST			0x1F
#define RATE_COUNT			32
// KRS 0FH turns key rate scaling off (p. 43), so a rate is the same at every pitch. //? KRS's effect is not
// measured by this version.
#define KRS_OFF				0x0F
// DL is the top 5 bits of the level where decay 1 hands over to decay 2; 00H is the loudest, 1FH the quietest
// (p. 43). 1FH lets decay 1 run its whole way; 00H ends it as soon as the attack does.
#define DL_LOUDEST			0x00
#define DL_QUIETEST			0x1F

// The common control register: MEM4MB, sound RAM is 4 Mbit, set before anything goes into it (p. 5), and MVOL at
// its loudest (scsp_sound.c).
#define SCSP_COMMON_CONTROL		0x400
#define SCSP_MEM4MB			(1 << 9)
#define SCSP_MVOL_MAX			0x000F

// The monitor word: MSLC in bits 15-11 (sdk/sound/slot.h); the bits watched are 6-0, under CA.
#define SCSP_MONITOR			0x408
#define MSLC_SHIFT			11
#define MONITOR_BITS			0x007F

// Timer A at $418: TACTL in bits 10-8 (0: a count each sample), TIMA in bits 7-0, a request each time the count
// reaches FFH (sdk/sound/slot.h, p. 92-94); written 0, the requests come every 256 samples.
#define SCSP_TIMER_A			0x418
#define TICK_SAMPLES			256

// The main CPU's interrupt registers (p. 28-29 and 96-97; the offsets are the native emulator's,
// emu/src/system_bus/system_bus.cpp): MCIEB enables, MCIPD shows whether enabled or not, MCIRE clears.
#define SCSP_MCIEB			0x42A
#define SCSP_MCIPD			0x42C
#define SCSP_MCIRE			0x42E
#define INT_TIMER_A			(1 << 6)	// Table 4.38: bit 6, timer A

// The DSP's microprogram, 128 steps of 64 bits at $800 (p. 32), cleared as scsp_sound_init does: the BIOS leaves a
// program running that writes sound RAM. MIXS 0's first word, bits 19-4, at $E80 (p. 33, Figure 4.7).
#define SCSP_DSP_MPRO			0x800
#define SCSP_DSP_MPRO_WORDS		(128 * 4)
#define SCSP_MIXS			0xE80

// --- The sound: a square wave of 64 16-bit samples at a quarter of full scale, looped. At OCT 0, FNS 0 a slot
// reads a sample a sample (p. 73), so the test's tone is 44,100 / 64 = 689 Hz; the burst is two octaves up.
#define WAVE_ADDR			0x10000
#define WAVE_SAMPLES			64
#define WAVE_LEVEL			0x2000
#define TEST_SLOT			0
#define MARK_SLOT			1
#define TEST_OCT			0
#define MARK_OCT			1
#define BURST_OCT			2

// --- The schedule, in ticks of 256 samples (44,100 samples a second, p. 92 Table 4.36: a tick is 5.805 ms).
#define FS				44100
#define COUNTDOWN_SECONDS		5		// before the start mark: time to start a recording
#define MARK_TICKS			172		// the start mark: 1.0 s
#define MARK_GAP_TICKS			172		// silence after it
#define REF_TICKS			86		// the reference's key on to its key off: 0.5 s
#define REF_LEVEL_TICKS			43		// its level: the largest MIXS of its last 0.25 s
#define GAP_TICKS			43		// silence before each test's burst: 0.25 s
#define BURST_TICKS			2		// the burst: 11.6 ms
#define BURST_LEAD_TICKS		9		// burst key on to test key on: 52.2 ms
#define HOLD_TICKS			9		// a release test's key on to its key off
// The windows. //? Sized from the native emulator's table (scsp.cpp: a whole attack takes 10.7 s at AR 01H, 8 s at
// 02H, halving every two values; a whole decay twelve times as long), which is no reference: an attack window
// longer than the native's attack, a decay window of 2 s whatever its rate, where the level reached says the rate.
#ifndef SCSP_ENVELOPE_QUICK
#define WINDOW_ZERO			172		// rate 00H: nothing must change, 1 s
#define WINDOW_DEFAULT			345		// 2.0 s
#define WINDOW_ATTACK_SLOW		2412		// AR 01H-02H: 14.0 s
#define WINDOW_ATTACK_MID		1206		// AR 03H-04H: 7.0 s
#define WINDOW_ATTACK_FAST		689		// AR 05H-08H: 4.0 s
#else
// The scsp_envelope_quick disc: every window 4 ticks, so the native emulator reaches the result pages in about
// a minute, to see them laid out; its numbers measure nothing.
#define WINDOW_ZERO			4
#define WINDOW_DEFAULT			4
#define WINDOW_ATTACK_SLOW		4
#define WINDOW_ATTACK_MID		4
#define WINDOW_ATTACK_FAST		4
#endif

// --- The level read from MIXS: a decay's crossing is judged on the largest magnitude of POLL_GROUP reads, so one
// read that lands between the stack's clearing and the slot's send can't end it early.
#define POLL_GROUP			8
#define THRESHOLDS			4
// Below the reference, in dB: an attack crosses them going up, the decays and the release going down.
static const int8_t _attack_db[THRESHOLDS] = { -40, -20, -6, -1 };
static const int8_t _decay_db[THRESHOLDS] = { -1, -6, -20, -40 };
#define LEVEL_NONE			INT16_MIN	// no level: MIXS read 0 at the end, or never live
// MIXS counts as live from this reference up: -40 dB of it is still a magnitude of 1, so no threshold is 0 and a
// read of 0 can't pass for an attack's crossing.
#define REF_LEVEL_MIN			100

// --- What is kept.
enum {
	SEG_ATTACK,
	SEG_DECAY1,
	SEG_DECAY2,
	SEG_RELEASE,
	SEG_COUNT
};

static const char *const _seg_names[SEG_COUNT] = { "attack", "decay1", "decay2", "release" };

#define CHANGES_MAX			48
#define CROSS_NONE			UINT32_MAX

typedef struct {
	uint32_t frt;		// FRT ticks (phi/8) from the window's start
	uint16_t value;		// the monitor's bits 6-0 after the change
} change_t;

typedef struct {
	uint32_t window;			// ticks
	uint32_t frt;				// FRT ticks over the window
	uint16_t start;				// the monitor's bits 6-0 at the window's start
	uint16_t changes;			// changes seen, those past CHANGES_MAX included
	uint32_t cross[THRESHOLDS];		// FRT ticks from the start to each crossing, CROSS_NONE if none
	uint16_t level_end;			// the largest MIXS magnitude of the window's last group
	change_t change[CHANGES_MAX];
} result_t;

static result_t _results[SEG_COUNT][RATE_COUNT];

// The reference: slot 0's MIXS magnitude at full level, and the thresholds below it.
static uint16_t _ref_level;
static uint16_t _thr_attack[THRESHOLDS];
static uint16_t _thr_decay[THRESHOLDS];

// The FRT summed while polling (a 16-bit count at phi/8 wraps every 19.5 ms; the loop reads it every few us).
static uint32_t _frt;
static uint16_t _frt_last;

// Each slot's $00 without KYONB and KYONEX.
static uint16_t _slot_control[SLOT_COUNT];

// The console's cursor escape, ESC [ row ; col H, as in the hello sample.
#define STRINGIFY_(x)			#x
#define STRINGIFY(x)			STRINGIFY_(x)
#define AT(row, col)			"\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"
#define CLEAR				"\x1b[2J"
#define VERSION				"scsp_envelope 0.2.0 (#202)"

#define PAGE_FIELDS			480	// 8 s at 60 Hz
#define CYCLES_SCALE			1000	// cycles a sample are shown to 3 decimals
#define FRT_CYCLES_PER_TICK		8
#define RATES_A_PAGE			16

static inline void __always_inline
_frt_poll(void)
{
	const uint16_t now = cpu_frt_count_get();

	_frt += (uint16_t)(now - _frt_last);
	_frt_last = now;
}

// One poll: true when timer A's request came (and it is cleared).
static inline bool __always_inline
_tick_poll(void)
{
	_frt_poll();

	if ((SCSP_REG(SCSP_MCIPD) & INT_TIMER_A) == 0) {
		return false;
	}

	SCSP_REG(SCSP_MCIRE) = INT_TIMER_A;

	return true;
}

static void
_ticks_wait(uint32_t count)
{
	for (uint32_t n = 0; n < count; ) {
		n += _tick_poll() ? 1 : 0;
	}
}

static inline uint16_t __always_inline
_mixs_magnitude(void)
{
	const int16_t v = (int16_t)SCSP_REG(SCSP_MIXS);

	return (uint16_t)((v < 0) ? -v : v);
}

// KYONEX keys every slot on or off by its KYONB (p. 35), so each write gives every slot's KYONB its state: only the
// one written changes, the others are off between tests.
static void
_slot_key(uint32_t slot, bool on)
{
	const uint16_t control = _slot_control[slot] | (on ? KYONB : 0);

	SLOT_REG(slot, SLOT_CONTROL) = control;
	SLOT_REG(slot, SLOT_CONTROL) = control | KYONEX;
}

static void
_slot_set(uint32_t slot, uint32_t oct, uint16_t eg_attack, uint16_t eg_release, bool send)
{
	_slot_control[slot] = LPCTL_NORMAL | ((WAVE_ADDR >> 16) & 0x000F);

	SLOT_REG(slot, SLOT_CONTROL) = _slot_control[slot];
	SLOT_REG(slot, SLOT_SA_LO) = WAVE_ADDR & 0xFFFF;
	SLOT_REG(slot, SLOT_LSA) = 0;
	SLOT_REG(slot, SLOT_LEA) = WAVE_SAMPLES;
	SLOT_REG(slot, SLOT_EG_ATTACK) = eg_attack;
	SLOT_REG(slot, SLOT_EG_RELEASE) = eg_release;
	SLOT_REG(slot, SLOT_LEVEL) = 0;
	SLOT_REG(slot, SLOT_MOD) = 0;
	SLOT_REG(slot, SLOT_PITCH) = (uint16_t)((oct & OCT_MASK) << OCT_SHIFT);
	SLOT_REG(slot, SLOT_LFO) = 0;
	SLOT_REG(slot, SLOT_DSP_SEND) = send ? (uint16_t)((TEST_MIXS << ISEL_SHIFT) | IMXL_FULL) : 0;
	SLOT_REG(slot, SLOT_DIRECT) = DISDL_FULL;
}

static uint16_t
_eg_attack(uint32_t ar, uint32_t d1r, uint32_t d2r)
{
	return (uint16_t)((d2r << D2R_SHIFT) | (d1r << D1R_SHIFT) | ar);
}

static uint16_t
_eg_release(uint32_t dl, uint32_t rr)
{
	return (uint16_t)((KRS_OFF << KRS_SHIFT) | (dl << DL_SHIFT) | rr);
}

static void
_scsp_init(void)
{
	smpc_smc_sndoff_call();

	SCSP_REG(SCSP_COMMON_CONTROL) = SCSP_MEM4MB | SCSP_MVOL_MAX;

	for (uint32_t i = 0; i < SCSP_DSP_MPRO_WORDS; i++) {
		SCSP_REG(SCSP_DSP_MPRO + 2 * i) = 0;
	}

	// No sound request to the SH-2: timer A's request is polled.
	SCSP_REG(SCSP_MCIEB) = 0;

	// Every slot silent and keyed off, its direct, effect and DSP sends at nothing.
	for (uint32_t slot = 0; slot < SLOT_COUNT; slot++) {
		_slot_control[slot] = 0;
		SLOT_REG(slot, SLOT_CONTROL) = 0;
		SLOT_REG(slot, SLOT_EG_RELEASE) = _eg_release(DL_LOUDEST, RATE_FASTEST);
		SLOT_REG(slot, SLOT_DSP_SEND) = 0;
		SLOT_REG(slot, SLOT_DIRECT) = 0;
	}

	SLOT_REG(0, SLOT_CONTROL) = KYONEX;

	for (uint32_t i = 0; i < WAVE_SAMPLES; i++) {
		SOUND_RAM_WORD(WAVE_ADDR + 2 * i) = (i < WAVE_SAMPLES / 2) ? WAVE_LEVEL : (uint16_t)-WAVE_LEVEL;
	}

	SCSP_REG(SCSP_MONITOR) = TEST_SLOT << MSLC_SHIFT;

	SCSP_REG(SCSP_TIMER_A) = 0;
	SCSP_REG(SCSP_MCIRE) = INT_TIMER_A;
}

static uint32_t
_window(uint32_t seg, uint32_t rate)
{
	if (rate == 0) {
		return WINDOW_ZERO;
	}

	if (seg == SEG_ATTACK) {
		if (rate <= 2) {
			return WINDOW_ATTACK_SLOW;
		}

		if (rate <= 4) {
			return WINDOW_ATTACK_MID;
		}

		if (rate <= 8) {
			return WINDOW_ATTACK_FAST;
		}
	}

	return WINDOW_DEFAULT;
}

// The reference: slot 0 at full level, its largest MIXS magnitude over the last REF_LEVEL_TICKS, and the levels
// REF * 10^(dB / 20) the tests' crossings are judged against.
static void
_reference(void)
{
	_slot_set(TEST_SLOT, TEST_OCT, _eg_attack(RATE_FASTEST, 0, 0), _eg_release(DL_LOUDEST, RATE_FASTEST), true);
	_slot_key(TEST_SLOT, true);
	_ticks_wait(REF_TICKS - REF_LEVEL_TICKS);

	uint16_t level = 0;

	for (uint32_t n = 0; n < REF_LEVEL_TICKS; ) {
		n += _tick_poll() ? 1 : 0;

		const uint16_t m = _mixs_magnitude();

		level = (m > level) ? m : level;
	}

	_slot_key(TEST_SLOT, false);

	_ref_level = level;

	for (uint32_t i = 0; i < THRESHOLDS; i++) {
		_thr_attack[i] = (uint16_t)lroundf((float)level * powf(10.0f, (float)_attack_db[i] / 20.0f));
		_thr_decay[i] = (uint16_t)lroundf((float)level * powf(10.0f, (float)_decay_db[i] / 20.0f));
	}
}

// A window: the monitor's changes, and MIXS's crossings of the thresholds (going up for an attack, down for the
// rest), with the FRT's time from the window's start. A decay's window starts at its key on, before the attack has
// lifted the level: its crossings down count once a group has reached the first threshold (armed false); a
// release's starts at its key off, from the full level (armed true).
static void
_measure(result_t *result, uint32_t window, bool rising, bool armed)
{
	const uint16_t *const thr = rising ? _thr_attack : _thr_decay;
	const bool mixs_live = (_ref_level >= REF_LEVEL_MIN);
	uint32_t next = 0;
	uint16_t group = 0;
	uint32_t group_reads = 0;
	uint16_t last = SCSP_REG(SCSP_MONITOR) & MONITOR_BITS;

	result->window = window;
	result->start = last;
	result->changes = 0;
	result->level_end = 0;

	for (uint32_t i = 0; i < THRESHOLDS; i++) {
		result->cross[i] = CROSS_NONE;
	}

	_frt_poll();

	const uint32_t frt_start = _frt;

	for (uint32_t ticks = 0; ticks < window; ) {
		ticks += _tick_poll() ? 1 : 0;

		const uint16_t value = SCSP_REG(SCSP_MONITOR) & MONITOR_BITS;

		if (value != last) {
			if (result->changes < CHANGES_MAX) {
				result->change[result->changes].frt = _frt - frt_start;
				result->change[result->changes].value = value;
			}

			result->changes++;
			last = value;
		}

		const uint16_t m = _mixs_magnitude();

		group = (m > group) ? m : group;
		group_reads++;

		if (group_reads < POLL_GROUP) {
			continue;
		}

		// A group's largest magnitude: the level, judged against the next threshold not yet crossed.
		if (!armed && (group >= thr[0])) {
			armed = true;
		}

		while (mixs_live && armed && (next < THRESHOLDS) &&
		    (rising ? (group >= thr[next]) : (group <= thr[next]))) {
			result->cross[next] = _frt - frt_start;
			next++;
		}

		result->level_end = group;
		group = 0;
		group_reads = 0;
	}

	result->frt = _frt - frt_start;
}

static void
_test(uint32_t seg, uint32_t rate)
{
	uint16_t eg_attack;
	uint16_t eg_release;

	switch (seg) {
	case SEG_ATTACK:
		// D1R 0 holds the level the attack reaches.
		eg_attack = _eg_attack(rate, 0, 0);
		eg_release = _eg_release(DL_LOUDEST, RATE_FASTEST);
		break;
	case SEG_DECAY1:
		eg_attack = _eg_attack(RATE_FASTEST, rate, 0);
		eg_release = _eg_release(DL_QUIETEST, RATE_FASTEST);
		break;
	case SEG_DECAY2:
		// DL 00H: decay 1 ends where the attack does, and decay 2 runs from the top.
		eg_attack = _eg_attack(RATE_FASTEST, RATE_FASTEST, rate);
		eg_release = _eg_release(DL_LOUDEST, RATE_FASTEST);
		break;
	default:
		eg_attack = _eg_attack(RATE_FASTEST, 0, 0);
		eg_release = _eg_release(DL_LOUDEST, rate);
		break;
	}

	_slot_set(TEST_SLOT, TEST_OCT, eg_attack, eg_release, true);

	_ticks_wait(GAP_TICKS);

	_slot_key(MARK_SLOT, true);
	_ticks_wait(BURST_TICKS);
	_slot_key(MARK_SLOT, false);
	_ticks_wait(BURST_LEAD_TICKS - BURST_TICKS);

	_slot_key(TEST_SLOT, true);

	if (seg == SEG_RELEASE) {
		_ticks_wait(HOLD_TICKS);
		_slot_key(TEST_SLOT, false);
	}

	_measure(&_results[seg][rate], _window(seg, rate), seg == SEG_ATTACK,
	    (seg == SEG_ATTACK) || (seg == SEG_RELEASE));

	SLOT_REG(TEST_SLOT, SLOT_EG_RELEASE) = _eg_release(DL_LOUDEST, RATE_FASTEST);
	_slot_key(TEST_SLOT, false);
}

static void
_screen_show(void)
{
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

static void
_run(void)
{
	for (uint32_t left = COUNTDOWN_SECONDS; left > 0; left--) {
		dbgio_printf(CLEAR AT(2, 2) VERSION AT(4, 2) "the start mark in %lu s", (unsigned long)left);
		_screen_show();
		vdp2_tvmd_vblank_in_next_wait(60);
	}

	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(15);

	// The first request after TIMA is written may come early: the ticks are counted from one.
	_ticks_wait(1);

	_slot_set(MARK_SLOT, MARK_OCT, _eg_attack(RATE_FASTEST, 0, 0), _eg_release(DL_LOUDEST, RATE_FASTEST), false);
	_slot_key(MARK_SLOT, true);
	_ticks_wait(MARK_TICKS);
	_slot_key(MARK_SLOT, false);
	_ticks_wait(MARK_GAP_TICKS);

	_reference();

	_slot_set(MARK_SLOT, BURST_OCT, _eg_attack(RATE_FASTEST, 0, 0), _eg_release(DL_LOUDEST, RATE_FASTEST), false);

	for (uint32_t seg = 0; seg < SEG_COUNT; seg++) {
		for (uint32_t rate = 0; rate < RATE_COUNT; rate++) {
			cpu_intc_mask_set(mask);
			dbgio_printf(CLEAR AT(2, 2) VERSION AT(4, 2) "measuring: %s %02lX" AT(6, 2) "MIXS reference: %u",
			    _seg_names[seg], (unsigned long)rate, (unsigned int)_ref_level);
			_screen_show();
			cpu_intc_mask_set(15);

			// Back on a tick's edge: the screen took a frame or two.
			_ticks_wait(1);

			_test(seg, rate);
		}
	}

	cpu_intc_mask_set(mask);
}

// FRT ticks from a window's start in samples, by the window's own FRT count over its ticks.
static uint32_t
_samples(const result_t *result, uint32_t frt)
{
	if (result->frt == 0) {
		return 0;
	}

	return (uint32_t)(((uint64_t)frt * result->window * TICK_SAMPLES + result->frt / 2) / result->frt);
}

// Cycles a sample, times CYCLES_SCALE, from a window's FRT ticks.
static uint32_t
_cycles_x1000(const result_t *result)
{
	const uint64_t samples = (uint64_t)result->window * TICK_SAMPLES;

	return (uint32_t)(((uint64_t)result->frt * FRT_CYCLES_PER_TICK * CYCLES_SCALE + samples / 2) / samples);
}

// A level against the reference, in hundredths of a dB.
static int32_t
_level_cdb(uint16_t level)
{
	if ((level == 0) || (_ref_level == 0)) {
		return LEVEL_NONE;
	}

	return (int32_t)lroundf(2000.0f * log10f((float)level / (float)_ref_level));
}

static void
_cycles_range(uint32_t *low, uint32_t *high)
{
	*low = UINT32_MAX;
	*high = 0;

	for (uint32_t seg = 0; seg < SEG_COUNT; seg++) {
		for (uint32_t rate = 0; rate < RATE_COUNT; rate++) {
			const uint32_t c = _cycles_x1000(&_results[seg][rate]);

			*low = (c < *low) ? c : *low;
			*high = (c > *high) ? c : *high;
		}
	}
}

static void
_page_summary(void)
{
	uint32_t moved = 0;

	for (uint32_t seg = 0; seg < SEG_COUNT; seg++) {
		for (uint32_t rate = 0; rate < RATE_COUNT; rate++) {
			moved += (_results[seg][rate].changes != 0) ? 1 : 0;
		}
	}

	uint32_t low;
	uint32_t high;

	_cycles_range(&low, &high);

	dbgio_printf(CLEAR AT(1, 1) VERSION);
	dbgio_printf(AT(3, 1) "MIXS 0 reference level: %u", (unsigned int)_ref_level);
	dbgio_printf(AT(4, 1) "cycles a sample: %lu.%03lu to %lu.%03lu", (unsigned long)(low / CYCLES_SCALE),
	    (unsigned long)(low % CYCLES_SCALE), (unsigned long)(high / CYCLES_SCALE),
	    (unsigned long)(high % CYCLES_SCALE));
	dbgio_printf(AT(6, 1) "$408 bits 6-0 at the first test: %02X", (unsigned int)_results[0][0].start);
	dbgio_printf(AT(7, 1) "tests where they moved: %lu of %u", (unsigned long)moved,
	    (unsigned int)(SEG_COUNT * RATE_COUNT));
	dbgio_printf(AT(8, 1) "rate 10H, first changes (sample:bits):");

	for (uint32_t seg = 0; seg < SEG_COUNT; seg++) {
		const result_t *result = &_results[seg][0x10];

		// AT() takes numbers only: a computed place goes through the escape's own format.
		dbgio_printf("\x1b[%lu;1H%s from %02X, %u changes", (unsigned long)(9 + 2 * seg), _seg_names[seg],
		    (unsigned int)result->start, (unsigned int)result->changes);

		for (uint32_t i = 0; (i < 3) && (i < result->changes) && (i < CHANGES_MAX); i++) {
			dbgio_printf("\x1b[%lu;%luH%lu:%02X", (unsigned long)(10 + 2 * seg), (unsigned long)(1 + 13 * i),
			    (unsigned long)_samples(result, result->change[i].frt), (unsigned int)result->change[i].value);
		}
	}

	dbgio_printf(AT(18, 1) "pages: this, then each segment in two");
	dbgio_printf(AT(19, 1) "(rates 00-0F, 10-1F), 8 s each. A row:");
	dbgio_printf(AT(20, 1) "rate, $408 changes, the samples from");
	dbgio_printf(AT(21, 1) "the window's start to MIXS crossing");
	dbgio_printf(AT(22, 1) "4 levels below the reference (dB on");
	dbgio_printf(AT(23, 1) "the page), and the level at the end");
	dbgio_printf(AT(24, 1) "in hundredths of a dB.");
}

static void
_page_segment(uint32_t seg, uint32_t first)
{
	const int8_t *const db = (seg == SEG_ATTACK) ? _attack_db : _decay_db;

	dbgio_printf(CLEAR AT(1, 1) "%s %02lX-%02lX: %d %d %d %d dB", _seg_names[seg], (unsigned long)first,
	    (unsigned long)(first + RATES_A_PAGE - 1), (int)db[0], (int)db[1], (int)db[2], (int)db[3]);

	for (uint32_t i = 0; i < RATES_A_PAGE; i++) {
		const uint32_t rate = first + i;
		const result_t *result = &_results[seg][rate];
		char cells[THRESHOLDS][8];

		for (uint32_t t = 0; t < THRESHOLDS; t++) {
			if (result->cross[t] == CROSS_NONE) {
				snprintf(cells[t], sizeof(cells[t]), "     -");
			} else {
				snprintf(cells[t], sizeof(cells[t]), "%6lu", (unsigned long)_samples(result,
				    result->cross[t]));
			}
		}

		const int32_t end = _level_cdb(result->level_end);
		char end_cell[8];

		if (end == LEVEL_NONE) {
			snprintf(end_cell, sizeof(end_cell), "     -");
		} else {
			snprintf(end_cell, sizeof(end_cell), "%6ld", (long)end);
		}

		dbgio_printf("\x1b[%lu;1H%02lX %2u %s %s %s %s %s", (unsigned long)(3 + i), (unsigned long)rate,
		    (unsigned int)((result->changes > 99) ? 99 : result->changes), cells[0], cells[1], cells[2], cells[3],
		    end_cell);
	}
}

static void
_print_results(void)
{
	printf("scsp_envelope: reference %u thresholds_attack", (unsigned int)_ref_level);

	for (uint32_t i = 0; i < THRESHOLDS; i++) {
		printf(" %d:%u", (int)_attack_db[i], (unsigned int)_thr_attack[i]);
	}

	printf(" thresholds_decay");

	for (uint32_t i = 0; i < THRESHOLDS; i++) {
		printf(" %d:%u", (int)_decay_db[i], (unsigned int)_thr_decay[i]);
	}

	printf("\n");

	for (uint32_t seg = 0; seg < SEG_COUNT; seg++) {
		for (uint32_t rate = 0; rate < RATE_COUNT; rate++) {
			const result_t *result = &_results[seg][rate];
			const int8_t *const db = (seg == SEG_ATTACK) ? _attack_db : _decay_db;

			printf("scsp_envelope: %s %02lX ticks %lu frt %lu cross", _seg_names[seg], (unsigned long)rate,
			    (unsigned long)result->window, (unsigned long)result->frt);

			for (uint32_t t = 0; t < THRESHOLDS; t++) {
				if (result->cross[t] == CROSS_NONE) {
					printf(" %d:-", (int)db[t]);
				} else {
					printf(" %d:%lu", (int)db[t], (unsigned long)_samples(result, result->cross[t]));
				}
			}

			printf(" end %u start %02X changes %u", (unsigned int)result->level_end, (unsigned int)result->start,
			    (unsigned int)result->changes);

			for (uint32_t i = 0; (i < result->changes) && (i < CHANGES_MAX); i++) {
				printf(" %lu:%02X", (unsigned long)_samples(result, result->change[i].frt),
				    (unsigned int)result->change[i].value);
			}

			printf("\n");
		}
	}

	printf("scsp_envelope: done\n");
}

void
main(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	vdp2_sync();
	vdp2_sync_wait();

	cpu_frt_init(CPU_FRT_CLOCK_DIV_8);
	_frt_last = cpu_frt_count_get();
	_scsp_init();

	_run();
	_print_results();

	const uint32_t pages = 1 + SEG_COUNT * (RATE_COUNT / RATES_A_PAGE);

	for (uint32_t page = 0; true; page = (page + 1) % pages) {
		if (page == 0) {
			_page_summary();
		} else {
			_page_segment((page - 1) / 2, ((page - 1) % 2) * RATES_A_PAGE);
		}

		// The schedule is over: said on every page, with its number, so a photo says which page it is.
		dbgio_printf(AT(27, 1) "complete! page %lu of %lu", (unsigned long)(page + 1), (unsigned long)pages);
		_screen_show();
		vdp2_tvmd_vblank_in_next_wait(PAGE_FIELDS);
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}
