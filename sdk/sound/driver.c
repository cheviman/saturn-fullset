/**
 *    Name:         driver.c
 *    Description:  Janus's 68000 sound driver: the program the SCSP's 68EC000 runs from sound RAM. It
 *                  keys off the SCSP's slots and cuts them from the outputs, then executes the commands the SH-2's sound API puts
 *                  in the mailbox (scsp/sound.h) until the power is cut, keeps the rings of the long samples
 *                  it streams filled (#175), clears what the slots have played of the rings the SH-2 feeds (#17),
 *                  and plays a song's key ons and offs on the SCSP's timer A (#107). A feed whose blocks are shorter than
 *                  CA's is followed by that timer too (#1221).
 *    Version:      0.13.0
 *    Created:      23-11-2026
 *    Modified:     31-12-2026 (0.13.0: feeds of 8-bit samples, #1265); 30-12-2026 (0.12.0: feeds with short blocks, #1221); 28-12-2026 (0.11.1: the streams' copy by longs, unrolled, #1136); 26-12-2026 (0.11.0: HOLD, HOLD_STREAM and START, #1064); 25-12-2026 (0.10.0: SEND, #1019); 24-12-2026 (0.9.0: a song's LOOP and ONCE events, #707; 0.8.0: CHANGE, #999); 23-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>
#include <stdbool.h>

#include "slot.h"
#include "ring.h"
#include <scsp/sound.h>
#include <scsp/song.h>

void start(void) __attribute__((noreturn));

/* The link script's .bss bounds (sdk/cmake/m68k-sound-ram.ld). */
extern char __bss_start[];
extern char __bss_end[];

/* The mailbox: the 68000's side of the sound RAM, where the SH-2's sound API and this driver meet
 * (scsp/sound.h). Reached by the symbol vectors.sx exports at its first byte, not by the number: GCC
 * takes a constant pointer below 4 KB for an offset from NULL and refuses the access
 * (-Werror=array-bounds, "source object is likely at address zero"). */
extern volatile uint16_t mailbox[];

/* The shadow: the last word written to each slot's SCSP_SLOT_CONTROL without KYONEX (ST-077-R2 p. 35).
 * A key on while the slot is already on is ignored (p. 35), so a playing slot is keyed off before it is
 * keyed on again: the shadow holds the bits that must survive the key off. */
static uint16_t shadow[SCSP_SLOT_COUNT];

/* The last word written to each slot's SCSP_SLOT_DIRECT: its high byte (DISDL, DIPAN) is the slot's own sound,
 * its low byte (EFSDL, EFPAN) the level of the EFREG or the external input of the slot's number (ST-077-R2 p.
 * 86-87), so a command that sets one half writes the other half as it was (#108: the CD's audio goes through
 * slots 16 and 17's low byte, which PLAY and LEVEL on those slots must not clear). */
static uint16_t direct[SCSP_SLOT_COUNT];

/* SA is a 20-bit byte address: bits 15-0 in its own word, bits 19-16 in $00 (ST-077-R2 p. 37). The mailbox's
 * longs (a sample's length, its loop start, the ring's address) come in two words the same way. */
#define SA_HI_SHIFT		16
#define SA_LO_MASK		0xFFFF

static stream_t streams[SCSP_SLOT_COUNT];

/* The slots that stream, a bit each (bit n, slot n): with none, the driver's loop reads the mailbox and nothing
 * else, as it did before streams, so commands queued together run as close together as they did (#106). A slot with a
 * part of a feed (#17) is one of them, and has its bit in feed_mask too. */
static uint32_t active_mask;
static uint32_t feed_mask;

/* A slot's part of a feed (#17, scsp/sound.h): the SH-2 fills the ring, and the driver clears each block the slot has
 * left. Apart from stream_t, so a stream's service is as it was. */
typedef struct feed {
	uint32_t ring;			/* the ring's byte address in sound RAM */
	volatile uint16_t *status;	/* the part's status words */
	uint16_t blocks;
	uint16_t block;			/* the ring's block the slot was in at the last look */
	uint16_t entered;		/* blocks, from the play's first (SCSP_SOUND_FEED_S_ENTERED) */
	uint16_t cleared;		/* blocks cleared since the part was opened (SCSP_SOUND_FEED_S_CLEARED) */
	uint16_t clear;			/* the ring's block being cleared, or FILL_NONE */
	uint16_t clear_done;		/* samples of it cleared so far */
	uint16_t opening;		/* blocks of the first clearing left after that one */
	uint16_t started;		/* keyed on */
	uint16_t ca_new;		/* CA has given 0 since the key on: what it gives now is this play's (#403) */
	uint16_t samples;		/* samples a block: SCSP_SOUND_RING_BLOCK, or less for a short one (#1221) */
	uint16_t pcm8b;			/* the ring's samples are bytes (#1265) */
	/* A short block's feed, once keyed on: the slot's position is worked out from timer A (feed_clock()). Lengths
	 * in 2^-16 of a sample of the ring. */
	uint16_t pitch;			/* the slot's OCT and FNS as written to it (feed_rate()) */
	uint16_t seen;			/* timer_ticks at the last look */
	uint32_t into;			/* the slot's place in its block */
	uint32_t size;			/* a block */
	uint32_t per_tick;		/* what the slot plays in a tick */
	uint32_t next_tick;		/* what it is taken to play in the tick under way: less after a change of pitch */
} feed_t;

static feed_t feeds[SCSP_SLOT_COUNT];

/* The slots a HOLD or a HOLD_STREAM prepared, a bit each: the START that follows keys them on (#1064). Always 0 outside a
 * group, which nothing gets into (scsp/sound.h). */
static uint32_t held_mask;

/* The feeds with blocks shorter than CA's 4096 samples (#1221) whose slots are keyed on, a bit each. They are not in
 * active_mask: CA can't tell where their slots are, so they are followed by the clock and MSLC passes them by. */
static uint32_t timed_mask;

/* Timer A's requests counted, and whether one has come that the song hasn't had. The counts of the SCSP's timers can
 * only be written (ST-077-R2 p. 94, TIMA (W)), so time is counted by their requests: one each 256 samples, the timer
 * counting every sample and never reloaded (start()). */
static uint16_t timer_ticks;
static uint16_t song_due;

static void
clock_look(void)
{
	if (!(SCSP_REG(SCSP_SCIPD) & SCSP_INT_TIMER_A))
		return;
	SCSP_REG(SCSP_SCIRE) = SCSP_INT_TIMER_A;
	timer_ticks++;
	song_due = 1;
}

/* A tick not looked at within 256 samples is one with the next: looked at wherever the driver can be that long. It
 * only ever puts a short feed's slot behind where it is, never ahead. */
static inline __attribute__((always_inline)) void
clock_keep(void)
{
	if (timed_mask)
		clock_look();
}

/* A slot's OCT and FNS as they are written for a short feed, and what it plays in a tick, in 2^-16 samples: 256
 * samples by (1024 + FNS) / 1024 by 2^OCT (ST-077-R2 p. 73). Under OCT 0 the low bits of FNS that the shift may drop
 * are written as 0, so the slot plays at the rate counted here whether it drops them or not.
 * //? Which of the two the chip does isn't measured (cheviman/saturn-fullset#336): the native drops them. */
static void song_service(void);

static uint16_t
feed_rate(uint16_t pitch, uint32_t *per_tick)
{
	const int16_t oct = (int16_t)(pitch >> SCSP_OCT_SHIFT << 12) >> 12;
	uint16_t step = SCSP_PITCH_ONE + (pitch & SCSP_FNS_MASK);

	if (oct < 0)
		step &= (uint16_t)~((1U << -oct) - 1U);
	*per_tick = (uint32_t)step << (14 + oct);
	return (pitch & (SCSP_OCT_MASK << SCSP_OCT_SHIFT)) | (step - SCSP_PITCH_ONE);
}

/* A refill goes in steps of STREAM_STEP samples, with the mailbox read between two steps: a command waits for at
 * most one step of each stream, not for a whole block (SCSP_SOUND_RING_BLOCK samples take the 68000 milliseconds).
 * A block has to be refilled before the slot comes back to it, a block's time later. */
#define STREAM_STEP		256
#define FILL_NONE		0xFFFF

/* Write the slot's SCSP_SLOT_DIRECT with the half in mask from value and the other half as it was. */
static void
direct_set(uint16_t slot, uint16_t mask, uint16_t value)
{
	direct[slot] = (direct[slot] & ~mask) | (value & mask);
	SCSP_SLOT_REG(slot, SCSP_SLOT_DIRECT) = direct[slot];
}

/* Key the slot off: clear KYONB in the shadow, write the control, then write it with KYONEX (ST-077-R2 p. 35). */
static void
key_off(uint16_t slot)
{
	shadow[slot] &= ~SCSP_KYONB;
	SCSP_SLOT_REG(slot, SCSP_SLOT_CONTROL) = shadow[slot];
	SCSP_SLOT_REG(slot, SCSP_SLOT_CONTROL) = shadow[slot] | SCSP_KYONEX;
}

/* Where the slot reads, in units of 4096 samples from its SA: MSLC picks the slot, CA gives it (ST-077-R2 p. 28 for
 * the register, p. 89 for what it gives). */
#if defined(SOUND_DRIVER_MODEL_CA_STALE)
/* For #403's test only, never in a program's driver: a model of a console whose CA still gives the slot's last play
 * for a while after a key on, which the native doesn't do (its key on puts CA at 0 at once). After a key on, the
 * first SOUND_DRIVER_MODEL_CA_STALE reads of the slot's CA give what the last read before the key on gave (0 for a
 * slot never read), then the native's CA. The console doesn't: its CA is the new play's from the first read
 * (feed_start()). */
static uint16_t ca_model_last[SCSP_SLOT_COUNT];
static uint16_t ca_model_stale[SCSP_SLOT_COUNT];
static uint16_t ca_model_old[SCSP_SLOT_COUNT];

static void
ca_model_key_on(uint16_t slot)
{
	ca_model_old[slot] = ca_model_last[slot];
	ca_model_stale[slot] = SOUND_DRIVER_MODEL_CA_STALE;
}
#else
static inline __attribute__((always_inline)) void
ca_model_key_on(uint16_t slot)
{
	(void)slot;
}
#endif

/* The slot MSLC picks, and the sample requests seen since it was written (MONITOR_SAMPLES at most). What each slot's CA
 * gave when it was last read, and whether it was read since the slot's last key on (a bit each).
 *
 * A read of CA right after MSLC changes gives the slot MSLC had before: on the console (US Model 2, 23-12-2026,
 * sdk/tests/sound_ca) in 48 changes of 48, and the read after it, 0.29 samples later, the new slot's. So the driver that
 * read it at once lost the music's slots as soon as a third was fed (#990). ST-077-R2 p. 88-89 says nothing of a wait.
 * //? The probe writes MSLC always just after a sample request: elsewhere in the sample it isn't measured. The SCSP goes
 * over its 32 slots once a sample, so the driver leaves MSLC alone for two whole samples before it reads CA, and
 * does the rest of its work meanwhile: MONITOR_SAMPLES requests, since the first can come at once. */
#define MONITOR_SAMPLES		3
static uint16_t monitored;
static uint16_t monitor_samples;
static uint32_t ca_known;
static uint16_t ca_last[SCSP_SLOT_COUNT];

#if defined(SOUND_DRIVER_MODEL_CA_LATE)
/* For the test only, never in a program's driver: a model of a console whose CA is still the slot's that MSLC had before
 * until a sample request has come since MSLC was written. The native's is the new slot's at once. */
static uint16_t ca_model_before;
#endif

static uint16_t
ca_read(uint16_t slot)
{
	const uint16_t ca = (SCSP_REG(SCSP_MONITOR) >> SCSP_CA_SHIFT) & SCSP_CA_MASK;
#if defined(SOUND_DRIVER_MODEL_CA_LATE)
	if (monitor_samples == 0)
		return ca_model_before;
#endif
#if defined(SOUND_DRIVER_MODEL_CA_STALE)
	ca_model_last[slot] = ca;
	if (ca_model_stale[slot] != 0) {
		ca_model_stale[slot]--;
		return ca_model_old[slot];
	}
#else
	(void)slot;
#endif
	return ca;
}

/* Look at the slot MSLC picks, once it has had its samples, and pick the next that streams: called before each slot's
 * step, so each one is looked at in its turn. With one slot streaming MSLC never changes and CA is read every time. */
static void
monitor_step(void)
{
#if !defined(SOUND_DRIVER_TEST_CA_AT_ONCE)
	if (monitor_samples < MONITOR_SAMPLES) {
		if (SCSP_REG(SCSP_SCIPD) & SCSP_INT_SAMPLE) {
			SCSP_REG(SCSP_SCIRE) = SCSP_INT_SAMPLE;
			monitor_samples++;
		}
		if (monitor_samples < MONITOR_SAMPLES)
			return;
	}
#endif
	uint16_t slot = monitored;
	uint32_t bit = (uint32_t)1 << slot;

	/* A feed's slot not keyed on yet has nothing to follow. */
	if ((active_mask & bit) && (!(feed_mask & bit) || feeds[slot].started)) {
		ca_last[slot] = ca_read(slot);
		ca_known |= bit;
	}
	do {
		slot++;
		bit <<= 1;
		if (slot == SCSP_SLOT_COUNT) {
			slot = 0;
			bit = 1;
		}
	} while (!(active_mask & bit));
	if (slot == monitored)
		return;
#if defined(SOUND_DRIVER_MODEL_CA_LATE)
	ca_model_before = (SCSP_REG(SCSP_MONITOR) >> SCSP_CA_SHIFT) & SCSP_CA_MASK;
#endif
	monitored = slot;
	monitor_samples = 0;
	SCSP_REG(SCSP_MONITOR) = slot << SCSP_MSLC_SHIFT;
	SCSP_REG(SCSP_SCIRE) = SCSP_INT_SAMPLE;
}

/* The slot is keyed on: what CA gave before is another play's. */
static inline __attribute__((always_inline)) void
ca_forget(uint16_t slot)
{
	ca_known &= ~((uint32_t)1 << slot);
	ca_model_key_on(slot);
}

/* Whether CA's ca can be taken as the play's that keyed the slot on last, *ca_new kept from one call to the next
 * (0 at the key on). It can once CA has given 0 since the key on: a play starts at SA, and CA is 0 for its first 4096
 * samples (p. 89). On the console that is the first read after the key on (feed_start(), #403's run): the wait never
 * holds there, and it guards the driver against an emulator or a chip that answered otherwise, at the cost of a
 * compare. It needs the driver to read CA within the play's first 4096 samples, which the services already need (a
 * refill or a clearing has a block's time). */
static inline __attribute__((always_inline)) bool
ca_is_new(uint16_t *ca_new, uint16_t ca)
{
#if defined(SOUND_DRIVER_TEST_CA_UNWAITED)
	/* For #403's test only: the driver before #403, which took the first CA after the key on as the play's. */
	(void)ca_new;
	(void)ca;
	return true;
#else
	if (!*ca_new && ca == 0)
		*ca_new = 1;
	return *ca_new != 0;
#endif
}

/* One step of the refill of the block s->fill: up to STREAM_STEP more of the sample's samples into it. Once the block
 * is whole: with the first block, the ring's sample at LEA is written the same as its first (the data at SA+LSA and
 * at SA+LEA are the same, ST-077-R2 p. 38), and the block is counted as silence or not. */
static void
stream_fill_step(stream_t *s)
{
	uint16_t count = SCSP_SOUND_RING_BLOCK - s->filled;
	if (count > STREAM_STEP)
		count = STREAM_STEP;
	const bool silence = stream_copy(s, (s->fill ? SCSP_SOUND_RING_BLOCK : 0) + s->filled, count);
	if (s->filled == 0)
		s->silent = silence;
	s->filled += count;
	if (s->filled < SCSP_SOUND_RING_BLOCK)
		return;

	if (s->fill == 0) {
		if (s->pcm8b) {
			volatile uint8_t *dst = (volatile uint8_t *)(uintptr_t)s->ring;
			dst[SCSP_SOUND_RING_LEA] = dst[0];
		} else {
			volatile uint16_t *dst = (volatile uint16_t *)(uintptr_t)s->ring;
			dst[SCSP_SOUND_RING_LEA] = dst[0];
		}
	}
	if (s->silent)
		s->zeros++;
	else
		s->zeros = 0;
	s->fill = FILL_NONE;
}

/* Start the refill of the ring's block (0 or 1) with the sample's next part. */
static void
stream_fill_start(stream_t *s, uint16_t block)
{
	s->fill = block;
	s->filled = 0;
}

/* The refill under way, whole, now. */
static void
stream_fill_finish(stream_t *s)
{
	while (s->fill != FILL_NONE) {
		stream_fill_step(s);
		clock_keep();
	}
}

/* Give the slot its registers, its control word last, without keying it on. With SCSP_KYONB as kyonb the next KYONEX, on
 * any slot, starts it from what they hold then (ST-077-R2 p. 35; p. 25, Figure 4.2, for the words); with 0 none does until
 * KYONB is written (slot_hold()). control holds LPCTL and PCM8B; SA's high bits and kyonb are added here. */
static inline __attribute__((always_inline)) void
slot_prepare(uint16_t slot, uint16_t kyonb, uint32_t sa, uint16_t control, uint16_t lsa, uint16_t lea,
	uint16_t eg_attack, uint16_t eg_release, uint16_t tl, uint16_t pitch, uint16_t dipan)
{
	/* Key the slot off first if it plays (ST-077-R2 p. 35: a key on while the slot is already on is
	 * ignored). */
	if (shadow[slot] & SCSP_KYONB)
		key_off(slot);

	SCSP_SLOT_REG(slot, SCSP_SLOT_SA_LO) = sa & SA_LO_MASK;
	SCSP_SLOT_REG(slot, SCSP_SLOT_LSA) = lsa;
	SCSP_SLOT_REG(slot, SCSP_SLOT_LEA) = lea;
	SCSP_SLOT_REG(slot, SCSP_SLOT_EG_ATTACK) = eg_attack;
	SCSP_SLOT_REG(slot, SCSP_SLOT_EG_RELEASE) = eg_release;
	SCSP_SLOT_REG(slot, SCSP_SLOT_LEVEL) = tl & SCSP_TL_MASK;
	SCSP_SLOT_REG(slot, SCSP_SLOT_MOD) = 0;
	SCSP_SLOT_REG(slot, SCSP_SLOT_LFO) = 0;
	/* Not SCSP_SLOT_DSP_SEND: it is SEND's, and stays whatever plays (#1019). start() clears it. */
	SCSP_SLOT_REG(slot, SCSP_SLOT_PITCH) = pitch;
	direct_set(slot, SCSP_DIRECT_SLOT_MASK, (SCSP_DISDL_FULL << SCSP_DISDL_SHIFT)
		| ((dipan & SCSP_DIPAN_MASK) << SCSP_DIPAN_SHIFT));

	/* The control word: KYONB, LPCTL, PCM8B, and the sample's high bits (ST-077-R2 p. 35-38). */
	shadow[slot] = kyonb | control | ((sa >> SA_HI_SHIFT) & SCSP_SA_HI_MASK);
	SCSP_SLOT_REG(slot, SCSP_SLOT_CONTROL) = shadow[slot];
}

/* Key the slot on with its registers as given (slot_prepare). PLAY's, STREAM's and the song's (#107). */
static __attribute__((noinline)) void
slot_key_on(uint16_t slot, uint32_t sa, uint16_t control, uint16_t lsa, uint16_t lea, uint16_t eg_attack,
	uint16_t eg_release, uint16_t tl, uint16_t pitch, uint16_t dipan)
{
	slot_prepare(slot, SCSP_KYONB, sa, control, lsa, lea, eg_attack, eg_release, tl, pitch, dipan);
	ca_forget(slot);
	SCSP_SLOT_REG(slot, SCSP_SLOT_CONTROL) = shadow[slot] | SCSP_KYONEX;
}

/* Key the slot on with SA, LSA, LEA and LPCTL as given, and the rest from the entry (PLAY's and STREAM's): the
 * fastest attack and release, so a sample sounds at its TL until it is keyed off or ends (slot.h). */
static void
slot_start(uint16_t slot, const volatile uint16_t *entry, uint32_t sa, uint16_t lsa, uint16_t lea, uint16_t lpctl)
{
	const uint16_t flags = entry[SCSP_SOUND_E_FLAGS / 2];

	slot_key_on(slot, sa, (lpctl << SCSP_LPCTL_SHIFT) | ((flags & SCSP_SOUND_F_PCM8B) ? SCSP_PCM8B : 0), lsa, lea,
		SCSP_EG_FASTEST & SCSP_AR_MASK, SCSP_EG_FASTEST & SCSP_RR_MASK, entry[SCSP_SOUND_E_LEVEL / 2],
		((entry[SCSP_SOUND_E_OCT / 2] & SCSP_OCT_MASK) << SCSP_OCT_SHIFT) | (entry[SCSP_SOUND_E_FNS / 2] & SCSP_FNS_MASK),
		entry[SCSP_SOUND_E_PAN / 2]);
}

/* Give the slot what slot_start() gives it and leave it for START to key on (#1064). Its KYONB is 0 until then: the next
 * slot of the group may have to be keyed off, and that KYONEX would start this one before the rest. */
static __attribute__((noinline)) void
slot_hold(uint16_t slot, const volatile uint16_t *entry, uint32_t sa, uint16_t lsa, uint16_t lea, uint16_t lpctl)
{
	const uint16_t flags = entry[SCSP_SOUND_E_FLAGS / 2];

	slot_prepare(slot, 0, sa, (lpctl << SCSP_LPCTL_SHIFT) | ((flags & SCSP_SOUND_F_PCM8B) ? SCSP_PCM8B : 0), lsa, lea,
		SCSP_EG_FASTEST & SCSP_AR_MASK, SCSP_EG_FASTEST & SCSP_RR_MASK, entry[SCSP_SOUND_E_LEVEL / 2],
		((entry[SCSP_SOUND_E_OCT / 2] & SCSP_OCT_MASK) << SCSP_OCT_SHIFT) | (entry[SCSP_SOUND_E_FNS / 2] & SCSP_FNS_MASK),
		entry[SCSP_SOUND_E_PAN / 2]);
	held_mask |= (uint32_t)1 << slot;
}

/* Key on every slot held, at the same sample: KYONB in each, then one KYONEX, which starts every slot that has it (ST-077-R2
 * p. 35), as a stereo feed's two are (feed_start()). A slot that plays already is not touched by it: a key on while the slot
 * is on is ignored (p. 35). A long sample's refills begin here. False with none held. */
static __attribute__((noinline)) bool
held_start(void)
{
	uint16_t last = SCSP_SLOT_COUNT;

	for (uint16_t slot = 0; slot < SCSP_SLOT_COUNT; slot++) {
		const uint32_t bit = (uint32_t)1 << slot;

		if (!(held_mask & bit))
			continue;
		shadow[slot] |= SCSP_KYONB;
		SCSP_SLOT_REG(slot, SCSP_SLOT_CONTROL) = shadow[slot];
		ca_forget(slot);
		if (streams[slot].active)
			active_mask |= bit;
		last = slot;
	}
	held_mask = 0;
	if (last == SCSP_SLOT_COUNT)
		return false;
	SCSP_SLOT_REG(last, SCSP_SLOT_CONTROL) = shadow[last] | SCSP_KYONEX;
	return true;
}

/* The slot's stream, or its part of a feed, ends: the driver stops filling or clearing its ring. The slot itself is
 * left as it is. */
static void
stream_stop(uint16_t slot)
{
	streams[slot].active = 0;
	streams[slot].fill = FILL_NONE;
	active_mask &= ~((uint32_t)1 << slot);
	feed_mask &= ~((uint32_t)1 << slot);
	timed_mask &= ~((uint32_t)1 << slot);
}

/* When the slot has moved to the ring's other block, the one it left is refilled with the sample's next part, a
 * step at each pass of the driver's loop: it has a block's time before the slot comes back. With LEA the same point
 * as LSA a lap is SCSP_SOUND_RING_LEA samples, so CA is 0 in the first block and 1 in the second. A refill still
 * under way when the slot moves on again has fallen behind the slot, which then reads a block not all written: it
 * is finished at once, so the stream at least goes on in order. //? A step every pass keeps ahead of a slot at the
 * test's rates (#175's test: 0.625 and 0.75, two streams at once); the most a stream can take on the console isn't
 * measured (#1-#3). Once two blocks in a row were past a one-pass sample's end, the slot plays silence and its
 * last sample has played: the slot is keyed off. */
static void
stream_service(uint16_t slot)
{
	stream_t *s = &streams[slot];
	const uint16_t ca = ca_last[slot];
	uint16_t b = (ca == 1) ? 1 : 0;

	/* Until CA is this play's, the slot is taken to be where the play starts: in block 0 (monitor_step(),
	 * ca_is_new()). */
	if (!(ca_known & ((uint32_t)1 << slot)) || !ca_is_new(&s->ca_new, ca))
		b = s->block;
	if (b != s->block) {
		stream_fill_finish(s);
		stream_fill_start(s, s->block);
		s->block = b;
	}
	if (s->fill != FILL_NONE)
		stream_fill_step(s);

	if (s->zeros >= 2) {
		key_off(slot);
		stream_stop(slot);
	}
}

/* One step of the clearing of the block f->clear: STREAM_STEP more samples of it, or what is left, two at a time.
 * Once the block is whole: with the ring's first one, the sample at LEA too, which is the same as the ring's first
 * (ST-077-R2 p. 38) and was last read before the slot came to that block; then it's counted, and not before, since
 * the SH-2 may write in it from there on. While the part opens, the next one is begun. */
static void
feed_clear_step(feed_t *f)
{
	uint16_t count = f->samples - f->clear_done;
	if (count > STREAM_STEP)
		count = STREAM_STEP;

	const uint32_t at = (uint32_t)f->clear * f->samples + f->clear_done;
	if (f->pcm8b) {
		ring_zero(f->ring + at, count);
	} else {
		volatile uint32_t *d = (volatile uint32_t *)(uintptr_t)(f->ring + 2 * at);
		for (uint16_t i = count / 2; i != 0; i--)
			*d++ = 0;
	}
	f->clear_done += count;
	if (f->clear_done < f->samples)
		return;

	if (f->clear == 0) {
		const uint32_t lea = (uint32_t)f->blocks * f->samples;
		if (f->pcm8b)
			((volatile uint8_t *)(uintptr_t)f->ring)[lea] = 0;
		else
			((volatile uint16_t *)(uintptr_t)f->ring)[lea] = 0;
	}
	f->cleared++;
	f->status[SCSP_SOUND_FEED_S_CLEARED / 2] = f->cleared;
	if (f->opening != 0) {
		f->opening--;
		f->clear++;
		f->clear_done = 0;
	} else {
		f->clear = FILL_NONE;
	}
}

/* The clearing under way, whole, now. */
static void
feed_clear_finish(feed_t *f)
{
	while (f->clear != FILL_NONE) {
		feed_clear_step(f);
		clock_keep();
	}
}

/* The slot has moved on a block: the one it left is to be cleared. */
static inline __attribute__((always_inline)) void
feed_advance(feed_t *f)
{
	feed_clear_finish(f);
	f->clear = f->block;
	f->clear_done = 0;
	if (++f->block == f->blocks)
		f->block = 0;
	f->entered++;
	f->status[SCSP_SOUND_FEED_S_ENTERED / 2] = f->entered;
}

/* When the slot has moved on, the block it left is cleared, a step at each pass of the driver's loop; a clearing still
 * under way then is finished at once, as a refill is (stream_service). A lap is the ring's blocks exactly (#185), so
 * CA goes from 0 to blocks - 1 and back. */
static __attribute__((noinline)) void
feed_service(uint16_t slot)
{
	feed_t *f = &feeds[slot];

	if (f->started && (ca_known & ((uint32_t)1 << slot))) {
		const uint16_t b = ca_last[slot];

		/* Nothing to follow before CA is this play's (ca_is_new()): the slot is in block 0 until then. Nor CA past
		 * the ring, which can't be this slot's. */
		if (ca_is_new(&f->ca_new, b)) {
			while (b < f->blocks && b != f->block)
				feed_advance(f);
		}
	}
	if (f->clear != FILL_NONE)
		feed_clear_step(f);
}

/* A short feed's slot moved on by the ticks since the last look. The first tick after the key on counts for nothing
 * (feed_start()), so the slot is never taken to be further than it is, by at most a tick and a pass of the driver's loop:
 * a block is left, and cleared, only once the slot has left it. */
static void
feed_clock(feed_t *f)
{
	for (int16_t ticks = (int16_t)(timer_ticks - f->seen); ticks > 0; ticks--) {
		f->seen++;
		f->into += f->next_tick;
		f->next_tick = f->per_tick;
		while (f->into >= f->size) {
			f->into -= f->size;
			feed_advance(f);
		}
	}
}

/* A short feed's pitch changes: the ticks so far at the old rate, and the one under way at the lower of the two. */
static uint16_t
feed_retime(feed_t *f, uint16_t pitch)
{
	uint32_t per_tick;

	feed_clock(f);
	f->pitch = feed_rate(pitch, &per_tick);
	f->next_tick = (per_tick < f->next_tick) ? per_tick : f->next_tick;
	f->per_tick = per_tick;
	return f->pitch;
}

static __attribute__((noinline)) void
timed_service(void)
{
	for (uint16_t slot = 0; slot < SCSP_SLOT_COUNT; slot++) {
		if (!(timed_mask & ((uint32_t)1 << slot)))
			continue;

		feed_t *f = &feeds[slot];

		clock_look();
		feed_clock(f);
		if (f->clear != FILL_NONE)
			feed_clear_step(f);
		song_service();
	}
}

/* Take the slot for its part of a feed: what it played stops, and the part's whole ring is cleared, a step at each
 * pass. TURN is written last, when the counters are already this play's. */
static __attribute__((noinline)) bool
feed_open(uint16_t slot, const volatile uint16_t *entry)
{
	const uint32_t part = ((uint32_t)entry[SCSP_SOUND_E_SA_HI / 2] << SA_HI_SHIFT)
		| entry[SCSP_SOUND_E_SA_LO / 2];
	const uint16_t blocks = entry[SCSP_SOUND_E_FEED_BLOCKS / 2];
	const uint16_t samples = entry[SCSP_SOUND_E_FEED_SAMPLES / 2];
	feed_t *f = &feeds[slot];

	if ((part & 3) || blocks < SCSP_SOUND_FEED_BLOCKS_MIN || blocks > SCSP_SOUND_FEED_BLOCKS_MAX
		|| samples < SCSP_SOUND_FEED_BLOCK_MIN || samples > SCSP_SOUND_RING_BLOCK
		|| (samples % SCSP_SOUND_FEED_BLOCK_MIN) != 0)
		return false;

	stream_stop(slot);
	if (shadow[slot] & SCSP_KYONB)
		key_off(slot);

	f->ring = part + SCSP_SOUND_FEED_RING;
	f->status = (volatile uint16_t *)(uintptr_t)part;
	f->blocks = blocks;
	f->samples = samples;
	f->pcm8b = entry[SCSP_SOUND_E_FLAGS / 2] & SCSP_SOUND_F_PCM8B;
	f->block = 0;
	f->entered = 0;
	f->cleared = 0;
	f->clear = 0;
	f->clear_done = 0;
	f->opening = blocks - 1;
	f->started = 0;
	f->ca_new = 0;
	f->status[SCSP_SOUND_FEED_S_ENTERED / 2] = 0;
	f->status[SCSP_SOUND_FEED_S_CLEARED / 2] = 0;
	f->status[SCSP_SOUND_FEED_S_TURN / 2] = entry[SCSP_SOUND_E_FEED_TURN / 2];

	/* STREAM stops another slot that streams its ring, by this field: this slot's ring is nobody's. */
	streams[slot].ring = 0;
	feed_mask |= (uint32_t)1 << slot;
	active_mask |= (uint32_t)1 << slot;
	return true;
}

/* Key on the slots of a feed: one KYONEX starts every slot with its KYONB set (ST-077-R2 p. 35), so a stereo feed's
 * two sides start at the same sample and stay together. Refused when a slot has no part of a feed, or plays it.
 *
 * After the KYONEX below, the slot's CA is the new play's from the driver's first read (#403). ST-077-R2 says KYONEX
 * executes the key on of every slot whose KYONB is set (p. 35, Figure 4.8) and that CA gives how many samples from SA
 * the slot's output is, in units of 4096 (p. 89); neither page says when CA gives the new play's. The console does at
 * once: sdk/tests/sound_ca 0.1.0 (08-12-2026, US Model 2, SAROO folder "E-403 soundca 904837a") read CA at $408 from
 * its 68000 right after each key on, some 470 cycles of the 68000's instruction times after the KYONEX write (its
 * calls and its loop's set-up, waits not counted), then once every 0.73 samples for 6,144 samples. A slot played to
 * CA 2 and keyed off and on at once, as slot_prepare() does here, gave 0 at its first read; so did one replayed after
 * its release (which read 0 already, #517) and one that never played; all three went to 1 at tick 16, 4096 samples
 * on. The driver reads CA later than that probe: KYONEX is this function's last write, and the command's return and
 * the loop come before feed_service() or stream_service() reads it. ca_is_new() stays as the guard it is
 * (sdk/tests/sound_replay's model of an old CA). */
static __attribute__((noinline)) bool
feed_start(uint16_t first, const volatile uint16_t *entry)
{
	const uint16_t slots = entry[SCSP_SOUND_E_FEED_SLOTS / 2];
	const uint16_t pitch = ((entry[SCSP_SOUND_E_OCT / 2] & SCSP_OCT_MASK) << SCSP_OCT_SHIFT)
		| (entry[SCSP_SOUND_E_FNS / 2] & SCSP_FNS_MASK);

	if (slots < 1 || slots > 2 || first + slots > SCSP_SLOT_COUNT)
		return false;
	for (uint16_t slot = first; slot < first + slots; slot++) {
		if (!(feed_mask & ((uint32_t)1 << slot)) || feeds[slot].started)
			return false;
	}

	for (uint16_t slot = first; slot < first + slots; slot++) {
		feed_t *f = &feeds[slot];

		uint16_t slot_pitch = pitch;

		if (f->samples < SCSP_SOUND_RING_BLOCK) {
			slot_pitch = feed_rate(pitch, &f->per_tick);
			f->pitch = slot_pitch;
			f->next_tick = f->per_tick;
			f->size = (uint32_t)f->samples << 16;
			f->into = 0;
		}
		slot_prepare(slot, SCSP_KYONB, f->ring,
			(SCSP_LPCTL_NORMAL << SCSP_LPCTL_SHIFT) | (f->pcm8b ? SCSP_PCM8B : 0), 0,
			(uint16_t)((uint32_t)f->blocks * f->samples),
			SCSP_EG_FASTEST & SCSP_AR_MASK, SCSP_EG_FASTEST & SCSP_RR_MASK, entry[SCSP_SOUND_E_LEVEL / 2],
			slot_pitch, entry[((slot == first) ? SCSP_SOUND_E_PAN : SCSP_SOUND_E_FEED_PAN_2) / 2]);
		f->started = 1;
		f->ca_new = 0;
		ca_forget(slot);
	}
	SCSP_SLOT_REG(first, SCSP_SLOT_CONTROL) = shadow[first] | SCSP_KYONEX;

#if !defined(SOUND_DRIVER_TEST_FEED_BY_CA)
	/* A request from before the key on is taken now, and the first one after it starts the count: nothing is known of
	 * how long it took to come. */
	clock_look();
	for (uint16_t slot = first; slot < first + slots; slot++) {
		if (feeds[slot].samples < SCSP_SOUND_RING_BLOCK) {
			feeds[slot].seen = (uint16_t)(timer_ticks + 1);
			timed_mask |= (uint32_t)1 << slot;
			active_mask &= ~((uint32_t)1 << slot);
		}
	}
#endif
	return true;
}

/* The song (#107): the image (scsp/song.h) the SH-2 copied into sound RAM, its events executed at the ticks of timer A
 * (start()). One song at a time; its voices are the slots from the play's first up.
 *
 * A word at a sound RAM byte address: the 68000 addresses sound RAM from 0 (scsp/sound.h). */
static inline uint16_t
song_word(uint32_t a)
{
	return *(const volatile uint16_t *)(uintptr_t)a;
}

/* A long at a sound RAM byte address: two words, the high one first, as the mailbox's (scsp/song.h). */
static inline uint32_t
song_long(uint32_t a)
{
	return ((uint32_t)song_word(a) << SA_HI_SHIFT) | song_word(a + 2);
}

/* Each voice's owner is the track whose note it plays: a KEY_OFF keys the voice off only for that track, so a track
 * turned off and on again doesn't cut a note another track started since. SONG_OWNER_NONE: it plays no note.
 *
 * Each voice's sounder is the track whose note it sounds, its release included (#208): the key on sets it, and it
 * stays after the KEY_OFF, until another key on takes the voice. A PITCH or a LEVEL reaches the voice only for its
 * sounder: satasset sends a note's changes until its release ends or another note takes its voice, so the driver
 * only has to keep a track turned off from changing anything. SONG_OWNER_NONE: it sounds no note of the song. */
#define SONG_OWNER_NONE		0xFF

static uint32_t song_base;
static uint32_t song_loop_to;	/* the event a play with the loop goes back to: the one after LOOP, or the first (#707) */
static uint32_t song_next;
static int32_t song_wait;	/* 1/256 of a sample at the tempo as written: the time left before the event at song_next */
static uint32_t song_tracks_off;
static uint16_t song_first;
static uint16_t song_voices;
static uint16_t song_tempo;
static uint16_t song_loop;
static uint16_t song_active;
static uint8_t song_owner[SCSP_SONG_VOICES_MAX];
static uint8_t song_sounder[SCSP_SONG_VOICES_MAX];

static void
song_init(void)
{
	song_active = 0;
	song_tempo = SCSP_SONG_TEMPO_AS_WRITTEN;
	song_tracks_off = 0;
	for (uint16_t v = 0; v < SCSP_SONG_VOICES_MAX; v++) {
		song_owner[v] = SONG_OWNER_NONE;
		song_sounder[v] = SONG_OWNER_NONE;
	}
}

/* Key off every voice that plays a note: the song stops or another starts, and no change reaches its releases. */
static void
song_key_off_voices(void)
{
	for (uint16_t v = 0; v < song_voices; v++) {
		if (song_owner[v] != SONG_OWNER_NONE) {
			key_off(song_first + v);
			song_owner[v] = SONG_OWNER_NONE;
		}
		song_sounder[v] = SONG_OWNER_NONE;
	}
}

/* Execute every event due: those whose time the ticks have reached. */
static void
song_execute(void)
{
	while (song_active && song_wait <= 0) {
		const uint16_t w = song_word(song_next + SCSP_SONG_E_OP);
		const uint16_t op = (w >> SCSP_SONG_OP_SHIFT) & SCSP_SONG_OP_MASK;
		const uint16_t track = (w >> SCSP_SONG_TRACK_SHIFT) & SCSP_SONG_TRACK_MASK;
		const uint16_t voice = w & SCSP_SONG_VOICE_MASK;

		switch (op) {
		case SCSP_SONG_OP_KEY_ON: {
			if (voice < song_voices && (song_tracks_off & ((uint32_t)1 << track))) {
				/* The note isn't keyed on, but it takes the voice: the note releasing there gets no more
				 * changes (satasset sends it none from here). */
				song_sounder[voice] = SONG_OWNER_NONE;
			} else if (voice < song_voices) {
				const uint32_t zone = song_base + song_long(song_base + SCSP_SONG_H_ZONES)
					+ (uint32_t)song_word(song_next + SCSP_SONG_E_ZONE) * SCSP_SONG_ZONE_SIZE;
				const uint32_t sa = song_base + song_long(zone + SCSP_SONG_Z_SA);
				const uint16_t control = song_word(zone + SCSP_SONG_Z_CONTROL);
				const uint16_t lsa = song_word(zone + SCSP_SONG_Z_LSA);
				const uint16_t lea = song_word(zone + SCSP_SONG_Z_LEA);
				const uint16_t eg_attack = song_word(zone + SCSP_SONG_Z_EG_ATTACK);
				const uint16_t eg_release = song_word(zone + SCSP_SONG_Z_EG_RELEASE);
				const uint16_t level = song_word(song_next + SCSP_SONG_E_LEVEL);
				const uint16_t pitch = song_word(song_next + SCSP_SONG_E_PITCH);
				const uint16_t slot = song_first + voice;

				/* A stream on the slot ends: the song takes it (scsp.h: the song's slots are its own). */
				stream_stop(slot);
				slot_key_on(slot, sa, control, lsa, lea, eg_attack, eg_release,
					level >> SCSP_SONG_TL_SHIFT, pitch, level & SCSP_SONG_DIPAN_MASK);
				song_owner[voice] = track;
				song_sounder[voice] = track;
			}
			song_next += SCSP_SONG_KEY_ON_SIZE;
			break;
		}

		case SCSP_SONG_OP_KEY_OFF:
			if (voice < song_voices && song_owner[voice] == track) {
				key_off(song_first + voice);
				song_owner[voice] = SONG_OWNER_NONE;
			}
			song_next += SCSP_SONG_EVENT_SIZE;
			break;

		case SCSP_SONG_OP_PITCH:
			/* Only a voice that still sounds this track's note, its release included (#203, #208): a track
			 * turned off keyed nothing on. */
			if (voice < song_voices && song_sounder[voice] == track)
				SCSP_SLOT_REG(song_first + voice, SCSP_SLOT_PITCH) = song_word(song_next + SCSP_SONG_E_VALUE);
			song_next += SCSP_SONG_CHANGE_SIZE;
			break;

		case SCSP_SONG_OP_LEVEL:
			if (voice < song_voices && song_sounder[voice] == track) {
				const uint16_t level = song_word(song_next + SCSP_SONG_E_VALUE);
				const uint16_t slot = song_first + voice;

				/* TL and DIPAN as a key on writes them (slot_key_on). */
				SCSP_SLOT_REG(slot, SCSP_SLOT_LEVEL) = (level >> SCSP_SONG_TL_SHIFT) & SCSP_TL_MASK;
				direct_set(slot, SCSP_DIRECT_SLOT_MASK, (SCSP_DISDL_FULL << SCSP_DISDL_SHIFT)
					| ((level & SCSP_SONG_DIPAN_MASK) << SCSP_DIPAN_SHIFT));
			}
			song_next += SCSP_SONG_CHANGE_SIZE;
			break;

		case SCSP_SONG_OP_WAIT:
			song_next += SCSP_SONG_EVENT_SIZE;
			break;

		case SCSP_SONG_OP_END:
			if (song_loop) {
				song_next = song_loop_to;
			} else {
				song_key_off_voices();
				song_active = 0;
				return;
			}
			break;

		case SCSP_SONG_OP_LOOP:
			song_next += SCSP_SONG_EVENT_SIZE;
			song_loop_to = song_next;
			break;

		case SCSP_SONG_OP_ONCE:
			if (!song_loop) {
				song_key_off_voices();
				song_active = 0;
				return;
			}
			song_next += SCSP_SONG_EVENT_SIZE;
			break;

		default:
			/* The image is not one this driver plays: stop it as without loop. */
			song_key_off_voices();
			song_active = 0;
			return;
		}

		song_wait += (int32_t)song_word(song_next + SCSP_SONG_E_DELTA) << SCSP_SONG_TEMPO_SHIFT;
	}
}

static bool
song_command(uint16_t op, const volatile uint16_t *entry)
{
	switch (op) {
	case SCSP_SOUND_OP_SONG_PLAY: {
		const uint32_t base = ((uint32_t)entry[SCSP_SOUND_E_SA_HI / 2] << SA_HI_SHIFT)
			| entry[SCSP_SOUND_E_SA_LO / 2];
		const uint16_t first = entry[SCSP_SOUND_E_SLOT / 2];
		const uint16_t voices = song_word(base + SCSP_SONG_H_VOICES);
		const uint16_t tracks = song_word(base + SCSP_SONG_H_TRACKS);

		if (base & 1 || song_word(base + SCSP_SONG_H_MAGIC) != SCSP_SONG_MAGIC
			|| song_word(base + SCSP_SONG_H_FORMAT) != SCSP_SONG_FORMAT
			|| voices == 0 || voices > SCSP_SONG_VOICES_MAX
			|| tracks == 0 || tracks > SCSP_SONG_TRACKS_MAX
			|| first + voices > SCSP_SLOT_COUNT)
			return false;

		song_key_off_voices();

		song_base = base;
		song_next = base + song_long(base + SCSP_SONG_H_EVENTS);
		song_loop_to = song_next;
		song_first = first;
		song_voices = voices;
		song_loop = entry[SCSP_SOUND_E_FLAGS / 2] & SCSP_SOUND_F_LOOP;
		song_tempo = SCSP_SONG_TEMPO_AS_WRITTEN;
		song_tracks_off = 0;
		for (uint16_t v = 0; v < SCSP_SONG_VOICES_MAX; v++) {
			song_owner[v] = SONG_OWNER_NONE;
			song_sounder[v] = SONG_OWNER_NONE;
		}
		song_wait = (int32_t)song_word(song_next + SCSP_SONG_E_DELTA) << SCSP_SONG_TEMPO_SHIFT;
		/* Clear timer A's request so the first tick is one that comes after the play (ST-077-R2 p. 96), and count it
		 * for the short feeds. */
		clock_look();
		song_due = 0;
		song_active = 1;
		return true;
	}

	case SCSP_SOUND_OP_SONG_STOP:
		song_key_off_voices();
		song_active = 0;
		return true;

	case SCSP_SOUND_OP_SONG_TEMPO: {
		const uint16_t tempo = entry[SCSP_SOUND_E_TEMPO / 2];
		if (tempo == 0)
			return false;
		song_tempo = tempo;
		return true;
	}

	case SCSP_SOUND_OP_SONG_TRACKS: {
		const uint32_t off = ((uint32_t)entry[SCSP_SOUND_E_TRACKS_HI / 2] << SA_HI_SHIFT)
			| entry[SCSP_SOUND_E_TRACKS_LO / 2];
		song_tracks_off = off;
		/* A track turned off: its sounding notes keyed off, and none of its changes reach their releases or the
		 * releases its notes left (#208), as nothing of a track turned off is heard changing. */
		for (uint16_t v = 0; v < song_voices; v++) {
			if (song_owner[v] != SONG_OWNER_NONE && (off & ((uint32_t)1 << song_owner[v]))) {
				key_off(song_first + v);
				song_owner[v] = SONG_OWNER_NONE;
			}
			if (song_sounder[v] != SONG_OWNER_NONE && (off & ((uint32_t)1 << song_sounder[v])))
				song_sounder[v] = SONG_OWNER_NONE;
		}
		return true;
	}

	default:
		return false;
	}
}

/* At a tick of timer A, every 256 samples (scsp/song.h): the events due, then the tick's time off the wait, scaled by
 * the tempo. The request is polled, so a tick is lost if the loop takes longer than a tick to come back here;
 * //? the 68000's loop time with streams and many key ons at once isn't measured on the console (#1-#3). */
static void
song_service(void)
{
	if (!song_active)
		return;
	clock_look();
	if (!song_due)
		return;

	song_due = 0;
	song_execute();
	if (song_active)
		song_wait -= (int32_t)SCSP_SONG_TICK_SAMPLES * song_tempo;
}

/* The slot's TL and DIPAN, while it plays or not (ST-077-R2 p. 72, 86). */
static void
level_set(uint16_t slot, uint16_t level, uint16_t pan)
{
	SCSP_SLOT_REG(slot, SCSP_SLOT_LEVEL) = level & SCSP_TL_MASK;
	direct_set(slot, SCSP_DIRECT_SLOT_MASK, (SCSP_DISDL_FULL << SCSP_DISDL_SHIFT)
		| ((pan & SCSP_DIPAN_MASK) << SCSP_DIPAN_SHIFT));
}

/* CHANGE (#999): the pitch, the level and place, or both, of the entry's slots. The slot's $10 is one word, so OCT and FNS
 * change together, and nothing else of the slot is written: its address goes on from where it is (p. 73). A wrong
 * count or slot refuses the entry before anything is written. */
static bool
change(const volatile uint16_t *entry)
{
	const uint16_t count = entry[SCSP_SOUND_E_CHANGES / 2];
	const volatile uint16_t * const changes = &entry[SCSP_SOUND_E_CHANGES_AT / 2];

	if (count == 0 || count > SCSP_SOUND_CHANGES_MAX)
		return false;

	for (uint16_t i = 0; i < count; i++) {
		if ((changes[(i * SCSP_SOUND_CHANGE_SIZE + SCSP_SOUND_C_SLOT) / 2] & SCSP_SOUND_C_SLOT_MASK) >= SCSP_SLOT_COUNT)
			return false;
	}

	for (uint16_t i = 0; i < count; i++) {
		const volatile uint16_t * const c = &changes[(i * SCSP_SOUND_CHANGE_SIZE) / 2];
		const uint16_t what = c[SCSP_SOUND_C_SLOT / 2];
		const uint16_t slot = what & SCSP_SOUND_C_SLOT_MASK;

		if (what & SCSP_SOUND_CHANGE_PITCH) {
			uint16_t pitch = c[SCSP_SOUND_C_PITCH / 2];

			if (timed_mask & ((uint32_t)1 << slot))
				pitch = feed_retime(&feeds[slot], pitch);
			SCSP_SLOT_REG(slot, SCSP_SLOT_PITCH) = pitch;
		}
		if (what & SCSP_SOUND_CHANGE_LEVEL) {
			const uint16_t level = c[SCSP_SOUND_C_LEVEL / 2];

			level_set(slot, level, level >> 8);
		}
	}
	return true;
}

/* A long sample on the slot (STREAM and HOLD_STREAM): its stream set up and the ring's first block filled, all but the key
 * on, which starts the slot on the ring from 0 to SCSP_SOUND_RING_LEA. False, nothing written, for an entry it refuses. */
static __attribute__((noinline)) bool
stream_prepare(uint16_t slot, const volatile uint16_t *entry)
{
	const uint16_t flags = entry[SCSP_SOUND_E_FLAGS / 2];
	uint32_t source = ((uint32_t)entry[SCSP_SOUND_E_SA_HI / 2] << SA_HI_SHIFT)
		| entry[SCSP_SOUND_E_SA_LO / 2];
	uint32_t length = ((uint32_t)entry[SCSP_SOUND_E_LENGTH_HI / 2] << SA_HI_SHIFT)
		| entry[SCSP_SOUND_E_LENGTH_LO / 2];
	uint32_t loop_start = ((uint32_t)entry[SCSP_SOUND_E_LOOP_HI / 2] << SA_HI_SHIFT)
		| entry[SCSP_SOUND_E_LSA / 2];
	uint32_t ring = ((uint32_t)entry[SCSP_SOUND_E_RING_HI / 2] << SA_HI_SHIFT)
		| entry[SCSP_SOUND_E_RING_LO / 2];
	uint16_t loop = flags & SCSP_SOUND_F_LOOP;
	uint16_t pcm8b = flags & SCSP_SOUND_F_PCM8B;

	/* Refused, nothing written: a sample the API wouldn't stream (scsp.h). A loop from the last sample is a
	 * loop of no length: the last sample is the loop's first again, so nothing is left between them. */
	if (length < 2 || ring == 0 || (loop && loop_start >= length - 1))
		return false;

	/* A ring feeds one slot at a time (scsp.h): another slot streaming it stops. */
	for (uint16_t it = 0; it < SCSP_SLOT_COUNT; it++) {
		if (it != slot && (active_mask & ((uint32_t)1 << it)) && streams[it].ring == ring) {
			stream_stop(it);
			key_off(it);
		}
	}

	/* This slot stops playing before its ring is filled: its old sound is not to play what the copy writes. */
	stream_stop(slot);
	if (shadow[slot] & SCSP_KYONB)
		key_off(slot);

	stream_t *s = &streams[slot];
	s->source = source;
	s->length = length;
	s->loop_start = loop_start;
	s->next = 0;
	s->ring = ring;
	s->pcm8b = pcm8b;
	s->loop = loop;
	s->block = 0;
	s->zeros = 0;
	s->ca_new = 0;
	s->active = 0;

	/* The first block whole before the key on, so the slot starts on written samples; the second in steps
	 * while the slot plays the first, as every refill after it (stream_service()). The slot loops over the
	 * ring with SA, LSA and LEA fixed while it plays. */
	stream_fill_start(s, 0);
	stream_fill_finish(s);
	stream_fill_start(s, 1);
	return true;
}

/* HOLD_STREAM (#1064): the long sample waits for START, which puts the slot in active_mask when it keys it on: there is no
 * slot to follow before. */
static __attribute__((noinline)) bool
stream_hold(uint16_t slot, const volatile uint16_t *entry)
{
	if (!stream_prepare(slot, entry))
		return false;
	slot_hold(slot, entry, streams[slot].ring, 0, SCSP_SOUND_RING_LEA, SCSP_LPCTL_NORMAL);
	streams[slot].active = 1;
	return true;
}

/* Execute one entry of the queue (scsp/sound.h): true if it was executed, false if it was refused. */
static bool
execute(const volatile uint16_t *entry)
{
	const uint16_t op = entry[SCSP_SOUND_E_OP / 2];
	const uint16_t slot = entry[SCSP_SOUND_E_SLOT / 2];

	/* A slot of SCSP_SLOT_COUNT or more, or an unknown opcode, is refused: nothing is written. */
	if (slot >= SCSP_SLOT_COUNT)
		return false;

	switch (op) {
	case SCSP_SOUND_OP_PLAY: {
		const uint16_t flags = entry[SCSP_SOUND_E_FLAGS / 2];
		uint32_t sa = ((uint32_t)entry[SCSP_SOUND_E_SA_HI / 2] << SA_HI_SHIFT)
			| entry[SCSP_SOUND_E_SA_LO / 2];
		uint16_t lpctl = (flags & SCSP_SOUND_F_LOOP) ? SCSP_LPCTL_NORMAL : SCSP_LPCTL_OFF;

		stream_stop(slot);
		slot_start(slot, entry, sa, entry[SCSP_SOUND_E_LSA / 2], entry[SCSP_SOUND_E_LEA / 2], lpctl);
		return true;
	}

	case SCSP_SOUND_OP_STOP:
		stream_stop(slot);
		key_off(slot);
		return true;

	case SCSP_SOUND_OP_LEVEL:
		level_set(slot, entry[SCSP_SOUND_E_LEVEL / 2], entry[SCSP_SOUND_E_PAN / 2]);
		return true;

	case SCSP_SOUND_OP_CHANGE:
		return change(entry);

	case SCSP_SOUND_OP_EFFECT:
		/* The slot's EFSDL and EFPAN: the level of its EFREG or external input to the DAC, and where it goes
		 * (ST-077-R2 p. 86-87, Tables 4.29 and 4.30); the slot's own DISDL and DIPAN as they were (#108). */
		direct_set(slot, SCSP_DIRECT_EFFECT_MASK, ((entry[SCSP_SOUND_E_LEVEL / 2] & SCSP_EFSDL_MASK) << SCSP_EFSDL_SHIFT)
			| (entry[SCSP_SOUND_E_PAN / 2] & SCSP_EFPAN_MASK));
		return true;

	case SCSP_SOUND_OP_SEND:
		/* How much of the slot goes into the DSP, and by which MIXS (ST-077-R2 p. 85), from now on (#1019). */
		SCSP_SLOT_REG(slot, SCSP_SLOT_DSP_SEND) = ((entry[SCSP_SOUND_E_PAN / 2] & SCSP_ISEL_MASK) << SCSP_ISEL_SHIFT)
			| (entry[SCSP_SOUND_E_LEVEL / 2] & SCSP_IMXL_MASK);
		return true;

	case SCSP_SOUND_OP_STREAM:
		if (!stream_prepare(slot, entry))
			return false;
		slot_start(slot, entry, streams[slot].ring, 0, SCSP_SOUND_RING_LEA, SCSP_LPCTL_NORMAL);
		streams[slot].active = 1;
		active_mask |= (uint32_t)1 << slot;
		return true;

	case SCSP_SOUND_OP_HOLD:
		stream_stop(slot);
		slot_hold(slot, entry, ((uint32_t)entry[SCSP_SOUND_E_SA_HI / 2] << SA_HI_SHIFT) | entry[SCSP_SOUND_E_SA_LO / 2],
			entry[SCSP_SOUND_E_LSA / 2], entry[SCSP_SOUND_E_LEA / 2],
			(entry[SCSP_SOUND_E_FLAGS / 2] & SCSP_SOUND_F_LOOP) ? SCSP_LPCTL_NORMAL : SCSP_LPCTL_OFF);
		return true;

	case SCSP_SOUND_OP_HOLD_STREAM:
		return stream_hold(slot, entry);

	case SCSP_SOUND_OP_START:
		return held_start();

	case SCSP_SOUND_OP_SONG_PLAY:
	case SCSP_SOUND_OP_SONG_STOP:
	case SCSP_SOUND_OP_SONG_TEMPO:
	case SCSP_SOUND_OP_SONG_TRACKS:
		return song_command(op, entry);

	case SCSP_SOUND_OP_FEED_OPEN:
		return feed_open(slot, entry);

	case SCSP_SOUND_OP_FEED_START:
		return feed_start(slot, entry);

	default:
		return false;
	}
}

/* The 68000 comes here from its reset vector (vectors.sx), with the stack pointer already loaded from
 * vector 0: C needs nothing else set up. */
void
start(void)
{
	/* Clear .bss, byte by byte: the stack is in .data (vectors.sx), so .bss is all the driver's own. */
	for (char *p = __bss_start; p < __bss_end; p++)
		*p = 0;

	/* SCSP set-up: key off every slot, then no slot reaches the DAC or the DSP (ST-077-R2 p. 35, 86). */
	for (uint16_t slot = 0; slot < SCSP_SLOT_COUNT; slot++) {
		SCSP_SLOT_REG(slot, SCSP_SLOT_CONTROL) = 0;
		SCSP_SLOT_REG(slot, SCSP_SLOT_DIRECT) = 0;
		SCSP_SLOT_REG(slot, SCSP_SLOT_DSP_SEND) = 0;
	}
	/* Key off every slot: KYONEX keys on or off by each slot's KYONB (ST-077-R2 p. 35). */
	SCSP_SLOT_REG(0, SCSP_SLOT_CONTROL) = SCSP_KYONEX;

	/* The DSP's program is already cleared: the SH-2 does it before it copies this driver, since the DSP
	 * writes into sound RAM while the 68000 is stopped (scsp_sound_init()). */

	/* The shadows are all 0: no slot is keyed on, none reaches the DAC, and neither does the CD's audio. */
	for (uint16_t slot = 0; slot < SCSP_SLOT_COUNT; slot++) {
		shadow[slot] = 0;
		direct[slot] = 0;
	}

	/* The streams are all inactive. */
	for (uint16_t slot = 0; slot < SCSP_SLOT_COUNT; slot++) {
		streams[slot].active = 0;
		streams[slot].fill = FILL_NONE;
	}
	active_mask = 0;
	feed_mask = 0;
	timed_mask = 0;
	timer_ticks = 0;
	song_due = 0;
	ca_known = 0;
	monitored = 0;
	monitor_samples = 0;
	SCSP_REG(SCSP_MONITOR) = 0 << SCSP_MSLC_SHIFT;
	SCSP_REG(SCSP_SCIRE) = SCSP_INT_SAMPLE;

	/* The song's clock (#107): timer A counting every sample from 0, never reloaded, so its interrupt request comes
	 * every 256 samples (scsp/song.h). Its request in SCIPD is polled, not taken: SCIEB is left as it is and the
	 * 68000 keeps the interrupt mask its reset set. */
	SCSP_REG(SCSP_TIMER_A) = 0 << SCSP_TACTL_SHIFT;
	song_init();

	/* Tell the SH-2 the driver is ready (scsp/sound.h). */
	mailbox[SCSP_SOUND_MB_READY / 2] = SCSP_SOUND_READY;

	uint16_t tail = 0;
	uint16_t done = 0;
	uint16_t refused = 0;

	for (;;) {
		uint16_t head = mailbox[SCSP_SOUND_MB_HEAD / 2];
		/* A HEAD the SH-2 wrote at SCSP_SOUND_QUEUE_LENGTH or more is not trusted: reduce it modulo the
		 * length (scsp/sound.h). */
		head %= SCSP_SOUND_QUEUE_LENGTH;

		while (tail != head) {
			const volatile uint16_t *entry = &mailbox[(SCSP_SOUND_MB_QUEUE + tail * SCSP_SOUND_ENTRY_SIZE) / 2];
			bool executed = execute(entry);

			if (executed)
				done++;
			else
				refused++;

			/* Write the counter's mailbox word, and only then move TAIL on (scsp/sound.h). */
			if (executed)
				mailbox[SCSP_SOUND_MB_DONE / 2] = done;
			else
				mailbox[SCSP_SOUND_MB_REFUSED / 2] = refused;

			tail = (tail + 1) % SCSP_SOUND_QUEUE_LENGTH;
			mailbox[SCSP_SOUND_MB_TAIL / 2] = tail;
			clock_keep();
		}

		if (timed_mask)
			timed_service();

		/* The streams: each one's ring refilled behind its slot, a step each. And the feeds' parts (#17): each
		 * one's ring cleared behind its slot. The song's tick is looked at after each slot's step, not once after
		 * all of them: a step is 256 samples copied or cleared, and on the native a stereo feed's two steps took
		 * up to 70 samples of output, so a tick's notes came that late (sdk/tests/song.py's song_feed, 05-12-2026,
		 * #17). Each feed or stream more would add its step, and a pass longer than a tick loses one. Now a tick
		 * waits for one step at most, however many slots stream. */
		if (active_mask) {
			for (uint16_t slot = 0; slot < SCSP_SLOT_COUNT; slot++) {
				if (active_mask & ((uint32_t)1 << slot)) {
					monitor_step();
					if (feed_mask & ((uint32_t)1 << slot))
						feed_service(slot);
					else
						stream_service(slot);
					song_service();
				}
			}
		}

		/* The song: its events due at a tick of timer A. */
		song_service();
	}
}
