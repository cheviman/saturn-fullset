/**
 *    Name:         main.c
 *    Description:  The SCSP's envelope rates on a console (#202): slot 0 plays a square wave through every AR, D1R,
 *                  D2R and RR value, 0 to 1FH, one at a time, and the master SH-2 times every change of the slot's
 *                  envelope in the monitor word ($408 bits 6-0: its segment and the top 5 bits of its attenuation).
 *                  The results go on the screen, a page each 8 s, for a photo, and through stdout (the master's SCI).
 *                  Built with SCSP_ENVELOPE_KRS (the scsp_envelope_krs disc) it measures key rate scaling instead: a
 *                  release at RR 08H for KRS 0, 1, 2, 4, 8, EH and FH at every OCT, FNS's top bit 0 and 1.
 *                  Built with SCSP_ENVELOPE_TIMER (the scsp_envelope_timer disc) it only times timer A, every slot
 *                  keyed off: the SH-2's side of the cycles a sample, with no envelope running (#221).
 *    Version:      0.4.3
 *    Created:      26-11-2026
 *    Modified:     26-12-2026 (0.4.3: MIXS 0's bits 19-4 are at $E82, cheviman/saturn-chevoz#337), 02-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The SCSP User's Manual (ST-077-R2 p. 40-43) says only that rate 00H changes the level by nothing and 1FH by the
 *    most; the time of each rate is what this disc is for. What the console answered to 0.2.0 (26-11-2026, US Model 2,
 *    SAROO 0.9, photos of its pages):
 *
 *    - The monitor word at $408: the manual places MSLC (the slot monitored, written) and CA (its read address) in
 *      it and nothing under CA. On the console bits 6-5 are the slot's segment (0 attack, 1 decay 1, 2 decay 2,
 *      3 release) and bits 4-0 the top 5 bits of its attenuation (0 the loudest, 1FH silence), the layout MAME reads:
 *      7FH at rest, and they moved in all 128 tests (release 10H: 40H at full level in decay 2, 60H at the key off,
 *      61H 1005 samples later, 62H at 2030). So the rates are timed there, a step of the level at a time.
 *    - MIXS 0, where slot 0 sends its output at IMXL 7H (0 dB, p. 84 Table 4.25), read 0 through the whole 0.5 s
 *      reference with the DSP's program cleared. That disc read $E80, which holds only bits 3-0 (Figure 4.7): the
 *      word with bits 19-4, $E82, is read since 0.4.3 and hasn't been read on a console.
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
#define FNS_MASK			0x03FF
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

// The main CPU's interrupt registers (p. 28-29 and 96-97): MCIEB enables, MCIPD shows whether enabled or not, MCIRE
// clears. Their offsets are scsp/map.h's SCSP_MCIEB, SCSP_MCIPD and SCSP_MCIRE (#496).
#define INT_TIMER_A			(1 << 6)	// Table 4.38: bit 6, timer A

// The DSP's microprogram, 128 steps of 64 bits at $800 (p. 32), cleared as scsp_sound_init does: the BIOS leaves a
// program running that writes sound RAM. MIXS 0, two words from $E80 (p. 33, Figure 4.7): the lower address holds
// bits 3-0 and the higher, $E82, bits 19-4, which is what is read.
#define SCSP_DSP_MPRO			0x800
#define SCSP_DSP_MPRO_WORDS		(128 * 4)
#define SCSP_MIXS			0xE82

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
#define REF_LEVEL_TICKS			43		// MIXS 0's largest magnitude over its last 0.25 s (0 on the console)
#define GAP_TICKS			43		// silence before each test's burst: 0.25 s
#define BURST_TICKS			2		// the burst: 11.6 ms
#define BURST_LEAD_TICKS		9		// burst key on to test key on: 52.2 ms
#define HOLD_TICKS			9		// a release test's key on to its key off
// The windows, the same for every segment. A whole attack fits the slow windows on the console (0.2.0: attack 01H
// made all its 22 changes in 14 s); a slow decay doesn't fit any window that keeps the disc short, and doesn't need
// to: it falls a step of the level in equal times, so two steps give its rate. 0.2.0's 2 s windows saw at most one
// step of decay 1 at 01H-02H (7 changes, the attack's 6 among them): the longer ones see a few.
#ifndef SCSP_ENVELOPE_QUICK
#define WINDOW_ZERO			172		// rate 00H: nothing must change, 1 s
#define WINDOW_DEFAULT			345		// 2.0 s
#define WINDOW_SLOW			2412		// 01H-02H: 14.0 s
#define WINDOW_MID			1206		// 03H-04H: 7.0 s
#define WINDOW_FAST			689		// 05H-08H: 4.0 s
#else
// The scsp_envelope_quick disc: every window 4 ticks, so the native emulator reaches the result pages in about
// a minute, to see them laid out; its numbers measure nothing.
#define WINDOW_ZERO			4
#define WINDOW_DEFAULT			4
#define WINDOW_SLOW			4
#define WINDOW_MID			4
#define WINDOW_FAST			4
#endif


// --- What is kept.
enum {
	SEG_ATTACK,
	SEG_DECAY1,
	SEG_DECAY2,
	SEG_RELEASE,
	SEG_COUNT
};

static const char *const _seg_names[SEG_COUNT] = { "attack", "decay1", "decay2", "release" };

// The monitor's bits: the segment (the SEG_* order is the console's, 0.2.0) and the level's top 5 bits.
#define MONITOR_SEGMENT(v)		(((v) >> 5) & 0x03)
#define MONITOR_LEVEL(v)		((v) & 0x1F)
// The middle point of a segment: the first change past half the level's range, going up in an attack (the level
// falls to 0) and down in the rest.
#define LEVEL_HALF			0x10

// An attack's 22 changes and a decay's 32 steps after its attack's few fit (0.2.0: 39 at most).
#define CHANGES_MAX			48
#define POINT_NONE			(-1)

typedef struct {
	uint32_t frt;		// FRT ticks (phi/8) from the window's start
	uint16_t value;		// the monitor's bits 6-0 after the change
} change_t;

typedef struct {
	uint32_t window;	// ticks
	uint32_t frt;		// FRT ticks over the window
	uint16_t start;		// the monitor's bits 6-0 at the window's start
	uint16_t changes;	// changes seen, those past CHANGES_MAX included
	change_t change[CHANGES_MAX];
} result_t;

static result_t _results[SEG_COUNT][RATE_COUNT];

static uint16_t _ref_level;

// The FRT summed while polling (a 16-bit count at phi/8 wraps every 19.5 ms; the loop reads it every few us).
static uint32_t _frt;
static uint16_t _frt_last;

// Each slot's $00 without KYONB and KYONEX.
static uint16_t _slot_control[SLOT_COUNT];

// The console's cursor escape, ESC [ row ; col H, as in the hello sample. AT() takes numbers only: a computed place
// goes through the escape's own format.
#define STRINGIFY_(x)			#x
#define STRINGIFY(x)			STRINGIFY_(x)
#define AT(row, col)			"\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"
#define CLEAR				"\x1b[2J"
#define VERSION				"scsp_envelope 0.4.2 (#202)"

#define PAGE_FIELDS			480	// 8 s at 60 Hz
#define CYCLES_SCALE			1000	// cycles a sample are shown to 3 decimals
#define FRT_CYCLES_PER_TICK		8
#define RATES_A_PAGE			16
#define CELL_SIZE			12	// "ssssss:vv" and its terminator
#define CURVE_CELLS_A_ROW		4
#define CURVE_ROWS			12	// CHANGES_MAX / CURVE_CELLS_A_ROW

// The curves shown whole, two a page: an attack's shape at two rates, and a decay's and a release's steps.
typedef struct {
	uint8_t seg;
	uint8_t rate;
} curve_t;

static const curve_t _curves[] = {
	{ SEG_ATTACK, 0x08 }, { SEG_ATTACK, 0x10 },
	{ SEG_DECAY1, 0x08 }, { SEG_RELEASE, 0x10 }
};

#define CURVE_COUNT			(sizeof(_curves) / sizeof(_curves[0]))
#define CURVES_A_PAGE			2

static inline void __always_inline
_frt_poll(void)
{
	const uint16_t now = cpu_frt_count_get();

	_frt += (uint16_t)(now - _frt_last);
	_frt_last = now;
}

// The back screen's colour shows the phase a test is in, and blinks while timer A's ticks come: a run that stops
// says by its colour where, and by its blinking whether the timer still ticks (0.4.0 stopped on the console at the
// KRS disc's 4th test, its screen alone saying which test). The back screen's colour is a VRAM word (user_init).
#define BACK_COLOR			(*(volatile uint16_t *)VDP2_VRAM_ADDR(3, 0x01FFFE))
// A colour word as rgb1555_t lays it out (gamemath/color/rgb1555.h): bit 15 the MSB, blue 14-10, green 9-5, red 4-0.
#define COLOR_WORD(r, g, b)		((uint16_t)(0x8000 | ((b) << 10) | ((g) << 5) | (r)))
#define PHASE_SCREEN			COLOR_WORD(0, 0, 0)	// black: the screen is drawn
#define PHASE_GAP			COLOR_WORD(0, 0, 16)	// blue: the silence before a key on
#define PHASE_HOLD			COLOR_WORD(0, 16, 0)	// green: the key on held
#define PHASE_MEASURE			COLOR_WORD(16, 0, 0)	// red: a window
#define PHASE_DIM			COLOR_WORD(8, 8, 8)	// added every other blink
#define BLINK_TICKS			16			// 93 ms

static uint16_t _phase = PHASE_SCREEN;
static uint32_t _ticks_seen;

static void
_phase_set(uint16_t phase)
{
	_phase = phase;
	BACK_COLOR = phase;
}

// When timer A's request hasn't come for TICK_TIMEOUT_FRT FRT ticks (about 0.5 s at NTSC 320's 26.8741 MHz / 8,
// some 82 ticks' time; the native before its FRT had TEMP read about 14 times as many FRT ticks a tick, its byte
// reads torn at a carry, #221, and stayed under it), the timer has stopped: the run notes the test and phase it
// stopped in, and every wait after it ends at once, so the run still reaches its pages.
#define TICK_TIMEOUT_FRT		1600000

static bool _stalled;
static uint16_t _stall_phase;
static uint32_t _stall_test;
static uint32_t _test_index;
static uint32_t _frt_tick_last;

// One poll: true when timer A's request came (and it is cleared), or once the timer has stopped.
static inline bool __always_inline
_tick_poll(void)
{
	if (_stalled) {
		return true;
	}

	_frt_poll();

	if ((SCSP_REG(SCSP_MCIPD) & INT_TIMER_A) == 0) {
		if ((_frt - _frt_tick_last) < TICK_TIMEOUT_FRT) {
			return false;
		}

		_stalled = true;
		_stall_phase = _phase;
		_stall_test = _test_index;

		return true;
	}

	SCSP_REG(SCSP_MCIRE) = INT_TIMER_A;

	_frt_tick_last = _frt;
	_ticks_seen++;

	if ((_ticks_seen % BLINK_TICKS) == 0) {
		BACK_COLOR = ((_ticks_seen / BLINK_TICKS) % 2 == 0) ? _phase : (uint16_t)(_phase | PHASE_DIM);
	}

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

// The $10 word: OCT, a 4-bit two's complement (p. 73), and FNS.
static uint16_t
_pitch(int32_t oct, uint32_t fns)
{
	return (uint16_t)((((uint32_t)oct & OCT_MASK) << OCT_SHIFT) | (fns & FNS_MASK));
}

static void
_slot_set_pitch(uint32_t slot, uint16_t pitch, uint16_t eg_attack, uint16_t eg_release, bool send)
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
	SLOT_REG(slot, SLOT_PITCH) = pitch;
	SLOT_REG(slot, SLOT_LFO) = 0;
	SLOT_REG(slot, SLOT_DSP_SEND) = send ? (uint16_t)((TEST_MIXS << ISEL_SHIFT) | IMXL_FULL) : 0;
	SLOT_REG(slot, SLOT_DIRECT) = DISDL_FULL;
}

static void
_slot_set(uint32_t slot, int32_t oct, uint16_t eg_attack, uint16_t eg_release, bool send)
{
	_slot_set_pitch(slot, _pitch(oct, 0), eg_attack, eg_release, send);
}

static uint16_t
_eg_attack(uint32_t ar, uint32_t d1r, uint32_t d2r)
{
	return (uint16_t)((d2r << D2R_SHIFT) | (d1r << D1R_SHIFT) | ar);
}

static uint16_t
_eg_release_krs(uint32_t krs, uint32_t dl, uint32_t rr)
{
	return (uint16_t)((krs << KRS_SHIFT) | (dl << DL_SHIFT) | rr);
}

static uint16_t
_eg_release(uint32_t dl, uint32_t rr)
{
	return _eg_release_krs(KRS_OFF, dl, rr);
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
_window(uint32_t rate)
{
	if (rate == 0) {
		return WINDOW_ZERO;
	}

	if (rate <= 2) {
		return WINDOW_SLOW;
	}

	if (rate <= 4) {
		return WINDOW_MID;
	}

	if (rate <= 8) {
		return WINDOW_FAST;
	}

	return WINDOW_DEFAULT;
}

// The reference: slot 0 at full level, its largest MIXS magnitude over the last REF_LEVEL_TICKS.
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
}

// A window: every change of the monitor's bits, with the FRT's time from the window's start, which is a tick's
// edge. It ends after `window` ticks, or at the first tick after `stop_changes` changes (0: never). The window kept is
// the ticks counted and its FRT count the one at the last of them, so _samples() turns FRT ticks into samples by
// whole ticks.
static void
_measure(result_t *result, uint32_t window, uint32_t stop_changes)
{
	uint16_t last = SCSP_REG(SCSP_MONITOR) & MONITOR_BITS;
	uint32_t frt_tick = 0;
	uint32_t ticks = 0;

	result->window = window;
	result->start = last;
	result->changes = 0;

	_frt_poll();

	const uint32_t frt_start = _frt;

	while (ticks < window) {
		if (_tick_poll()) {
			ticks++;
			frt_tick = _frt - frt_start;

			if ((stop_changes != 0) && (result->changes >= stop_changes)) {
				break;
			}
		}

		const uint16_t value = SCSP_REG(SCSP_MONITOR) & MONITOR_BITS;

		if (value != last) {
			if (result->changes < CHANGES_MAX) {
				result->change[result->changes].frt = _frt - frt_start;
				result->change[result->changes].value = value;
			}

			result->changes++;
			last = value;
		}
	}

	result->window = ticks;
	result->frt = frt_tick;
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

	_measure(&_results[seg][rate], _window(rate), 0);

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
			dbgio_printf(CLEAR AT(2, 2) VERSION AT(4, 2) "measuring: %s %02lX", _seg_names[seg],
			    (unsigned long)rate);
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

static uint32_t
_kept(const result_t *result)
{
	return (result->changes < CHANGES_MAX) ? result->changes : CHANGES_MAX;
}

// The three points a row shows, as indexes in the changes kept (POINT_NONE if none): the first change into the
// test's segment, the first past half the level's range in it, and its end: for an attack the first change out of
// it (the attack's end), for the rest the last change in it.
static void
_points(const result_t *result, uint32_t seg, int32_t points[3])
{
	const uint32_t kept = _kept(result);

	points[0] = POINT_NONE;
	points[1] = POINT_NONE;
	points[2] = POINT_NONE;

	for (uint32_t i = 0; i < kept; i++) {
		const uint16_t v = result->change[i].value;
		const bool in = (MONITOR_SEGMENT(v) == seg);

		if (in && (points[0] == POINT_NONE)) {
			points[0] = (int32_t)i;
		}

		if (in && (points[1] == POINT_NONE) &&
		    ((seg == SEG_ATTACK) ? (MONITOR_LEVEL(v) < LEVEL_HALF) : (MONITOR_LEVEL(v) >= LEVEL_HALF))) {
			points[1] = (int32_t)i;
		}

		if (seg == SEG_ATTACK) {
			if (!in && (points[0] != POINT_NONE) && (points[2] == POINT_NONE)) {
				points[2] = (int32_t)i;
			}
		} else if (in) {
			points[2] = (int32_t)i;
		}
	}
}

static void
_cell(char *cell, const result_t *result, int32_t point)
{
	if (point == POINT_NONE) {
		snprintf(cell, CELL_SIZE, "     -:--");
		return;
	}

	snprintf(cell, CELL_SIZE, "%6lu:%02X", (unsigned long)_samples(result, result->change[point].frt),
	    (unsigned int)result->change[point].value);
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
	dbgio_printf(AT(3, 1) "cycles a sample: %lu.%03lu to %lu.%03lu", (unsigned long)(low / CYCLES_SCALE),
	    (unsigned long)(low % CYCLES_SCALE), (unsigned long)(high / CYCLES_SCALE),
	    (unsigned long)(high % CYCLES_SCALE));
	dbgio_printf(AT(4, 1) "$408 bits 6-0 at the first test: %02X", (unsigned int)_results[0][0].start);
	dbgio_printf(AT(5, 1) "tests where they moved: %lu of %u", (unsigned long)moved,
	    (unsigned int)(SEG_COUNT * RATE_COUNT));
	dbgio_printf(AT(6, 1) "MIXS 0 reference level: %u", (unsigned int)_ref_level);

	dbgio_printf(AT(8, 1) "$408 bits 6-5: the segment (0 attack,");
	dbgio_printf(AT(9, 1) "1 decay1, 2 decay2, 3 release), 4-0:");
	dbgio_printf(AT(10, 1) "the level's top 5 bits (1F silent).");
	dbgio_printf(AT(12, 1) "pages: this, each segment in two");
	dbgio_printf(AT(13, 1) "(rates 00-0F, 10-1F), then the whole");
	dbgio_printf(AT(14, 1) "curves of 4 tests, 8 s each. A row:");
	dbgio_printf(AT(15, 1) "rate, changes, and sample:bits of the");
	dbgio_printf(AT(16, 1) "first change into the segment, the");
	dbgio_printf(AT(17, 1) "first past half the levels, and its");
	dbgio_printf(AT(18, 1) "end (attack: the change out of it;");
	dbgio_printf(AT(19, 1) "the rest: the last change in it), in");
	dbgio_printf(AT(20, 1) "samples from the key on (release:");
	dbgio_printf(AT(21, 1) "from the key off).");
}

static void
_page_segment(uint32_t seg, uint32_t first)
{
	dbgio_printf(CLEAR AT(1, 1) "%s %02lX-%02lX: start, half, end", _seg_names[seg], (unsigned long)first,
	    (unsigned long)(first + RATES_A_PAGE - 1));

	for (uint32_t i = 0; i < RATES_A_PAGE; i++) {
		const uint32_t rate = first + i;
		const result_t *result = &_results[seg][rate];
		int32_t points[3];
		char cells[3][CELL_SIZE];

		_points(result, seg, points);

		for (uint32_t p = 0; p < 3; p++) {
			_cell(cells[p], result, points[p]);
		}

		dbgio_printf("\x1b[%lu;1H%02lX %2u %s %s %s", (unsigned long)(3 + i), (unsigned long)rate,
		    (unsigned int)((result->changes > 99) ? 99 : result->changes), cells[0], cells[1], cells[2]);
	}
}

static void
_page_curves(uint32_t first)
{
	dbgio_printf(CLEAR);

	for (uint32_t c = 0; c < CURVES_A_PAGE; c++) {
		const curve_t *curve = &_curves[first + c];
		const result_t *result = &_results[curve->seg][curve->rate];
		const uint32_t row = 1 + c * (CURVE_ROWS + 1);
		const uint32_t kept = _kept(result);

		dbgio_printf("\x1b[%lu;1H%s %02X from %02X, %u changes:", (unsigned long)row, _seg_names[curve->seg],
		    (unsigned int)curve->rate, (unsigned int)result->start, (unsigned int)result->changes);

		for (uint32_t i = 0; i < kept; i++) {
			char cell[CELL_SIZE];

			_cell(cell, result, (int32_t)i);
			dbgio_printf("\x1b[%lu;%luH%s", (unsigned long)(row + 1 + i / CURVE_CELLS_A_ROW),
			    (unsigned long)(1 + 10 * (i % CURVE_CELLS_A_ROW)), cell);
		}
	}
}

static void
_print_results(void)
{
	printf("scsp_envelope: mixs_reference %u\n", (unsigned int)_ref_level);

	for (uint32_t seg = 0; seg < SEG_COUNT; seg++) {
		for (uint32_t rate = 0; rate < RATE_COUNT; rate++) {
			const result_t *result = &_results[seg][rate];

			printf("scsp_envelope: %s %02lX ticks %lu frt %lu start %02X changes %u", _seg_names[seg],
			    (unsigned long)rate, (unsigned long)result->window, (unsigned long)result->frt,
			    (unsigned int)result->start, (unsigned int)result->changes);

			for (uint32_t i = 0; i < _kept(result); i++) {
				printf(" %lu:%02X", (unsigned long)_samples(result, result->change[i].frt),
				    (unsigned int)result->change[i].value);
			}

			printf("\n");
		}
	}

	printf("scsp_envelope: done\n");
}

// --- The KRS disc (scsp_envelope_krs, SCSP_ENVELOPE_KRS): how key rate scaling speeds a rate up with the pitch. A
// release at RR 08H (a level every 16,384 samples with KRS off, 0.3.0) for each KRS of _krs_values at each OCT,
// -8 to 7, with FNS's top bit 0 and 1; each test keeps the samples a level of the release takes. //? KRS 03H, 05H-07H
// and 09H-0DH are not in it: the values in it show the rule, and they are what the run's 5 minutes allow.
#define KRS_RR				0x08
#define KRS_STOP_CHANGES		5	// the change into the release and 4 levels: 3 whole levels between them
#define KRS_WINDOW			276	// 1.6 s: 3 levels and a phase at RR 08H unscaled
#define KRS_GAP_TICKS			17	// 0.1 s of silence before each test
#define KRS_COUNTDOWN_SECONDS		3
#define OCT_COUNT			16	// OCT -8 to 7
#define OCT_LOWEST			(-8)
#define FNS_COUNT			2
#define VERSION_KRS			"scsp_envelope_krs 0.4.1 (#202)"

static const uint8_t _krs_values[] = { 0x0, 0x1, 0x2, 0x4, 0x8, 0xE, KRS_OFF };

#define KRS_COUNT			(sizeof(_krs_values) / sizeof(_krs_values[0]))

// FNS's top bit (p. 73: FNS is 10 bits): with it the key's pitch is half an octave up.
static const uint16_t _krs_fns[FNS_COUNT] = { 0x000, 0x200 };

static result_t _krs_results[KRS_COUNT][OCT_COUNT][FNS_COUNT];

static void
_krs_test(uint32_t k, uint32_t o, uint32_t f)
{
	_slot_set_pitch(TEST_SLOT, _pitch(OCT_LOWEST + (int32_t)o, _krs_fns[f]), _eg_attack(RATE_FASTEST, 0, 0),
	    _eg_release_krs(_krs_values[k], DL_LOUDEST, KRS_RR), false);

	_phase_set(PHASE_GAP);
	_ticks_wait(KRS_GAP_TICKS);

	_phase_set(PHASE_HOLD);
	_slot_key(TEST_SLOT, true);
	_ticks_wait(HOLD_TICKS);
	_slot_key(TEST_SLOT, false);

	_phase_set(PHASE_MEASURE);
	_measure(&_krs_results[k][o][f], KRS_WINDOW, KRS_STOP_CHANGES);
	_phase_set(PHASE_SCREEN);

	SLOT_REG(TEST_SLOT, SLOT_EG_RELEASE) = _eg_release(DL_LOUDEST, RATE_FASTEST);
}

// Whether timer A stopped, and in which test and phase, on the screen's row `row`.
static void
_stall_show(uint32_t row)
{
	if (!_stalled) {
		dbgio_printf("[%lu;1Htimer A: ticking", (unsigned long)row);
		return;
	}

	const char *phase = (_stall_phase == PHASE_GAP) ? "gap" : (_stall_phase == PHASE_HOLD) ? "hold" :
	    (_stall_phase == PHASE_MEASURE) ? "window" : "screen";

	dbgio_printf("[%lu;1Htimer A STOPPED: test %lu, in its %s", (unsigned long)row,
	    (unsigned long)(_stall_test + 1), phase);
}

static void
_run_krs(void)
{
	for (uint32_t left = KRS_COUNTDOWN_SECONDS; left > 0; left--) {
		dbgio_printf(CLEAR AT(2, 2) VERSION_KRS AT(4, 2) "starting in %lu s", (unsigned long)left);
		_screen_show();
		vdp2_tvmd_vblank_in_next_wait(60);
	}

	const uint8_t mask = cpu_intc_mask_get();

	for (uint32_t k = 0; k < KRS_COUNT; k++) {
		for (uint32_t o = 0; o < OCT_COUNT; o++) {
			for (uint32_t f = 0; f < FNS_COUNT; f++) {
				cpu_intc_mask_set(mask);
				dbgio_printf(CLEAR AT(2, 2) VERSION_KRS AT(4, 2) "measuring: KRS %X OCT %+ld FNS %03X"
				    AT(5, 2) "test %lu of %lu", (unsigned int)_krs_values[k],
				    (long)(OCT_LOWEST + (int32_t)o), (unsigned int)_krs_fns[f],
				    (unsigned long)(_test_index + 1), (unsigned long)(KRS_COUNT * OCT_COUNT * FNS_COUNT));
				_stall_show(7);
				_screen_show();
				cpu_intc_mask_set(15);

				_ticks_wait(1);
				_krs_test(k, o, f);
				_test_index++;
			}
		}
	}

	cpu_intc_mask_set(mask);
}

// The samples a release's level takes: from the first change to a level above 0 in the release to the last change
// kept in it, over the levels between them; 0 when fewer than two such changes came.
static uint32_t
_krs_period(const result_t *result)
{
	int32_t first = POINT_NONE;
	int32_t last = POINT_NONE;

	for (uint32_t i = 0; i < _kept(result); i++) {
		const uint16_t v = result->change[i].value;

		if ((MONITOR_SEGMENT(v) == SEG_RELEASE) && (MONITOR_LEVEL(v) != 0)) {
			first = (first == POINT_NONE) ? (int32_t)i : first;
			last = (int32_t)i;
		}
	}

	if ((first == POINT_NONE) || (last <= first)) {
		return 0;
	}

	const uint32_t levels = MONITOR_LEVEL(result->change[last].value) - MONITOR_LEVEL(result->change[first].value);
	const uint32_t span = _samples(result, result->change[last].frt) - _samples(result, result->change[first].frt);

	return (levels == 0) ? 0 : (span + levels / 2) / levels;
}

static void
_krs_cycles_range(uint32_t *low, uint32_t *high)
{
	*low = UINT32_MAX;
	*high = 0;

	for (uint32_t k = 0; k < KRS_COUNT; k++) {
		for (uint32_t o = 0; o < OCT_COUNT; o++) {
			for (uint32_t f = 0; f < FNS_COUNT; f++) {
				const result_t *result = &_krs_results[k][o][f];

				if (result->window == 0) {
					continue;
				}

				const uint32_t c = _cycles_x1000(result);

				*low = (c < *low) ? c : *low;
				*high = (c > *high) ? c : *high;
			}
		}
	}
}

static void
_page_krs_summary(void)
{
	uint32_t low;
	uint32_t high;

	_krs_cycles_range(&low, &high);

	dbgio_printf(CLEAR AT(1, 1) VERSION_KRS);
	dbgio_printf(AT(3, 1) "cycles a sample: %lu.%03lu to %lu.%03lu", (unsigned long)(low / CYCLES_SCALE),
	    (unsigned long)(low % CYCLES_SCALE), (unsigned long)(high / CYCLES_SCALE),
	    (unsigned long)(high % CYCLES_SCALE));
	dbgio_printf(AT(5, 1) "the samples a level of a release at");
	dbgio_printf(AT(6, 1) "RR 08H takes (16384 with KRS off),");
	dbgio_printf(AT(7, 1) "a page for each KRS, a row for each");
	dbgio_printf(AT(8, 1) "OCT, with FNS's top bit 0 and 1;");
	dbgio_printf(AT(9, 1) "- where fewer than 2 levels came.");
	_stall_show(11);
}

static void
_page_krs(uint32_t k)
{
	dbgio_printf(CLEAR AT(1, 1) "KRS %X: samples a level, RR 08H", (unsigned int)_krs_values[k]);
	dbgio_printf(AT(3, 1) "OCT   FNS 000   FNS 200");

	for (uint32_t o = 0; o < OCT_COUNT; o++) {
		char cells[FNS_COUNT][CELL_SIZE];

		for (uint32_t f = 0; f < FNS_COUNT; f++) {
			const uint32_t period = _krs_period(&_krs_results[k][o][f]);

			if (period == 0) {
				snprintf(cells[f], CELL_SIZE, "     -");
			} else {
				snprintf(cells[f], CELL_SIZE, "%6lu", (unsigned long)period);
			}
		}

		dbgio_printf("\x1b[%lu;1H%+3ld    %s    %s", (unsigned long)(4 + o), (long)(OCT_LOWEST + (int32_t)o),
		    cells[0], cells[1]);
	}
}

static void
_print_krs(void)
{
	for (uint32_t k = 0; k < KRS_COUNT; k++) {
		for (uint32_t o = 0; o < OCT_COUNT; o++) {
			for (uint32_t f = 0; f < FNS_COUNT; f++) {
				const result_t *result = &_krs_results[k][o][f];

				printf("scsp_envelope_krs: krs %X oct %+ld fns %03X period %lu ticks %lu frt %lu changes %u",
				    (unsigned int)_krs_values[k], (long)(OCT_LOWEST + (int32_t)o), (unsigned int)_krs_fns[f],
				    (unsigned long)_krs_period(result), (unsigned long)result->window,
				    (unsigned long)result->frt, (unsigned int)result->changes);

				for (uint32_t i = 0; i < _kept(result); i++) {
					printf(" %lu:%02X", (unsigned long)_samples(result, result->change[i].frt),
					    (unsigned int)result->change[i].value);
				}

				printf("\n");
			}
		}
	}

	printf("scsp_envelope_krs: done\n");
}

// The KRS disc is the same program with SCSP_ENVELOPE_KRS: both schedules are compiled, so neither's functions go
// unused, and the one not run is left out by the compiler.
#ifdef SCSP_ENVELOPE_KRS
#define KRS_DISC			true
#else
#define KRS_DISC			false
#endif

// The timer disc (#221): timer A alone, every slot keyed off by _scsp_init, polled as the tests poll it, so its FRT
// count over TIMER_TICKS requests is the cycles a sample with nothing of the envelope's in the loop. Printed as a
// test's line is ("ticks N frt M"), so the same reading takes both.
#ifdef SCSP_ENVELOPE_TIMER
#define TIMER_DISC			true
#else
#define TIMER_DISC			false
#endif
#define TIMER_TICKS			64	// 16,384 samples, about 0.37 s
#define TIMER_RUNS			8

static void
_run_timer(void)
{
	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(15);
	// The first request after TIMA is written may come early: the ticks are counted from one.
	_ticks_wait(1);

	// The runs go back to back, each from a request to the one TIMER_TICKS later, and are printed after: a printf
	// between them would put its own time, and a request that came during it, into the next run.
	static uint32_t frt[TIMER_RUNS];

	for (uint32_t run = 0; run < TIMER_RUNS; run++) {
		const uint32_t start = _frt;

		_ticks_wait(TIMER_TICKS);
		frt[run] = _frt - start;
	}

	cpu_intc_mask_set(mask);

	for (uint32_t run = 0; run < TIMER_RUNS; run++) {
		printf("scsp_envelope_timer: run %lu ticks %lu frt %lu\n", (unsigned long)run, (unsigned long)TIMER_TICKS,
		    (unsigned long)frt[run]);
	}

	printf("scsp_envelope_timer: done\n");
	dbgio_printf(CLEAR AT(2, 2) VERSION AT(4, 2) "timer A: %lu runs of %lu ticks, on stdout", (unsigned long)TIMER_RUNS,
	    (unsigned long)TIMER_TICKS);
	_screen_show();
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

	if (TIMER_DISC) {
		_run_timer();

		while (true) {
			vdp2_tvmd_vblank_in_next_wait(PAGE_FIELDS);
		}
	}

	if (KRS_DISC) {
		_run_krs();
		_print_krs();
	} else {
		_run();
		_print_results();
	}

	const uint32_t segment_pages = SEG_COUNT * (RATE_COUNT / RATES_A_PAGE);
	const uint32_t pages = KRS_DISC ? (1 + KRS_COUNT) : (1 + segment_pages + CURVE_COUNT / CURVES_A_PAGE);

	for (uint32_t page = 0; true; page = (page + 1) % pages) {
		if (KRS_DISC) {
			if (page == 0) {
				_page_krs_summary();
			} else {
				_page_krs(page - 1);
			}
		} else if (page == 0) {
			_page_summary();
		} else if (page <= segment_pages) {
			_page_segment((page - 1) / 2, ((page - 1) % 2) * RATES_A_PAGE);
		} else {
			_page_curves((page - 1 - segment_pages) * CURVES_A_PAGE);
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
