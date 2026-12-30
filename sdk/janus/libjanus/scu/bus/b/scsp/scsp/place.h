/**
 *    Name:         place.h
 *    Description:  Sounds with a place (#1242): from where the listener and each source are and how they move, each
 *                  slot's level, pan, pitch and reverb send, once a frame
 *    Version:      0.1.0
 *    Created:      30-12-2026
 *    Modified:     30-12-2026
 *    Author:       Sebastian Toyos
 *
 *    What is worked out, from d, the distance from the listener to the source, and p, the sine of the source's angle off
 *    the listener's middle plane (-1 all to the left, 1 all to the right; the dot product of the right axis and the unit
 *    vector to the source):
 *    - Level. The gain is 1 up to the near distance, then the curve's (scsp_place_curve_t). TL adds -16 log2(gain)
 *      steps to the sound's own: 16 steps are 6 dB (ST-077-R2 p. 72, Table 4.18), 255 the least there is.
 *    - Pan. DIPAN keeps one side whole and lowers the other 3 dB a step, or cuts it (p. 86, Table 4.28). A constant
 *      power law asks for left and right in the ratio r, r^2 = (1 - |p|) / (1 + |p|): the step nearest to it in dB is
 *      taken, and TL adds what keeps left^2 + right^2 the same at every step, 8 log2(1 + 2^-step) steps, so a source in
 *      front is 8 steps (3 dB) down in each side from one full to a side. Two sides can't tell front from back, or up
 *      from down. Nearer than the near distance p shrinks with d, so that a source that passes through the listener
 *      doesn't jump from one side to the other.
 *    - Pitch (Doppler), when sound_speed isn't 0: the sound's own times (c + vl) / (c + vs), c the speed of sound, vl
 *      the listener's speed towards the source and vs the source's away from the listener. vl and vs are kept within
 *      half of c either way, so the factor is from 1/3 to 3. The result goes to OCT and FNS (p. 73), and stops at
 *      OCT 7, FNS 1023 above and OCT -8, FNS 0 below.
 *    - Send, when send_near or send_far isn't 0: the slot's IMXL into the DSP's input send_input, send_near up to the
 *      near distance, send_far from the far one, and between them in a straight line of its steps. What the DSP does
 *      with it is the program's (scsp/dsp.h). The slot's send takes its sound after TL, so a far source's send is
 *      lower too. //? The console isn't measured.
 *
 *    A program includes this header by itself: <scsp/place.h>.
 */

#ifndef _JANUS_SCSP_PLACE_H_
#define _JANUS_SCSP_PLACE_H_

/// @file
/// @brief Sounds with a place: level, pan, pitch and reverb send of each source from where it and the listener are.

#include <sys/cdefs.h>

#include <stdbool.h>
#include <stdint.h>

#include <gamemath/fix16.h>
#include <gamemath/fix16/fix16_vec3.h>
#include <scsp.h>

__BEGIN_DECLS

/// @brief How a source's gain falls from the near distance to the far one.
typedef enum scsp_place_curve {
	/// @brief near / d, as sound does in the open: 6 dB down at each doubling. From the far distance on it stays at
	/// near / far.
	SCSP_PLACE_CURVE_INVERSE = 0,
	/// @brief (far - d) / (far - near): a straight line to silence, TL 255, at the far distance and past it.
	SCSP_PLACE_CURVE_LINEAR = 1
} scsp_place_curve_t;

/// @brief Who listens. Zeroed but for right, it has no Doppler and no send.
/// @details Positions, velocities, distances and sound_speed are in units of the program's own; velocities and
/// sound_speed per the same unit of time, any one.
typedef struct scsp_place_listener {
	/// @brief Where the listener is.
	fix16_vec3_t position;
	/// @brief The listener's right axis, of length 1: a camera matrix's row or column for x.
	fix16_vec3_t right;
	/// @brief The listener's velocity, for Doppler.
	fix16_vec3_t velocity;
	/// @brief The speed of sound; 0 for no Doppler.
	fix16_t sound_speed;
	/// @brief The DSP's input the sends go to, 0 to 15.
	uint8_t send_input;
	/// @brief The send's level up to the near distance, 0 to 7.
	uint8_t send_near;
	/// @brief The send's level from the far distance on, 0 to 7.
	uint8_t send_far;
} scsp_place_listener_t;

/// @brief What the module keeps of a source: not the program's to write.
typedef struct scsp_place_state {
	/// @brief The scsp_sound_init() the slot was given in.
	uint32_t starts;
	/// @brief The sounds the slot had been given to then: under another count, it is another sound's.
	uint16_t take;
	/// @brief The sound's own FNS.
	uint16_t own_fns;
	/// @brief The FNS sent last.
	uint16_t fns;
	/// @brief The sound's own OCT.
	int8_t own_oct;
	/// @brief The sound's own TL.
	uint8_t own_level;
	/// @brief The OCT sent last.
	int8_t oct;
	/// @brief The TL sent last.
	uint8_t level;
	/// @brief The DIPAN sent last.
	uint8_t pan;
	/// @brief The send sent last.
	uint8_t send;
	/// @brief Whether OCT, FNS, TL and DIPAN above were sent.
	bool sent;
	/// @brief Whether the source has its slot.
	bool live;
} scsp_place_state_t;

/// @brief A sound with a place, on a slot. Zeroed, it has no slot.
typedef struct scsp_place_source {
	/// @brief The slot, 0 to 31.
	uint8_t slot;
	/// @brief The curve between the near and the far distance.
	scsp_place_curve_t curve;
	/// @brief Up to here the sound has its own level.
	fix16_t near_distance;
	/// @brief Where the curve ends.
	fix16_t far_distance;
	/// @brief Where the source is.
	fix16_vec3_t position;
	/// @brief The source's velocity, for Doppler.
	fix16_vec3_t velocity;
	/// @brief The module's.
	scsp_place_state_t state;
} scsp_place_source_t;

/// @brief Works out a source's level, pan and pitch and its send, and queues nothing: for a sound the module doesn't
/// change itself, such as scsp_sound_pcm_change()'s.
/// @param listener Who listens.
/// @param source The source: its place, velocity, distances and curve.
/// @param own The sound's own level, oct and fns, what it has at the near distance, straight to a side and at rest.
/// Its pan and loop aren't read.
/// @param play Where level, pan, oct and fns are written; the rest is copied from own. It may be own.
/// @return The send's level, 0 to 7; 0 when send_near and send_far are 0.
///
/// ### Example
/// @code{.c}
/// const scsp_place_listener_t listener = { .right = { .x = FIX16(1.0) } };
/// scsp_place_source_t source = {
/// 	.near_distance = FIX16(1.0), .far_distance = FIX16(20.0),
/// 	.position = { .x = FIX16(4.0) }
/// };
/// scsp_sound_play_t play = { .loop = true };
/// uint8_t send = scsp_place_source_get(&listener, &source, &play, &play);
/// @endcode
uint8_t scsp_place_source_get(const scsp_place_listener_t *listener, const scsp_place_source_t *source,
    const scsp_sound_play_t *own, scsp_sound_play_t *play);

/// @brief Plays a sample on the source's slot, at its place from the first sample, and queues its send.
/// @param listener Who listens.
/// @param source The source, its slot, place and distances set.
/// @param sample The sample.
/// @param own The sound's own level, oct and fns, and its loop and loop_start. Its pan isn't read.
/// @return What scsp_sound_play() returns. On SCSP_SOUND_OK the source has the slot. A send the queue had no room for
/// goes with the next scsp_place_sources_update().
///
/// ### Example
/// @code{.c}
/// static scsp_place_source_t source = { .slot = 3, .near_distance = FIX16(1.0), .far_distance = FIX16(20.0) };
/// const scsp_place_listener_t listener = { .right = { .x = FIX16(1.0) } };
/// scsp_sound_sample_t sample = { 0 };
/// const scsp_sound_play_t engine = { .oct = -1, .loop = true };
/// source.position.z = FIX16(5.0);
/// int32_t err = scsp_place_source_play(&listener, &source, &sample, &engine);
/// @endcode
int32_t scsp_place_source_play(const scsp_place_listener_t *listener, scsp_place_source_t *source,
    const scsp_sound_sample_t *sample, const scsp_sound_play_t *own);

/// @brief Gives the source a slot that already plays, such as a feed's or one of scsp_sound_play_together()'s. The next
/// scsp_place_sources_update() sets its level, pan and pitch.
/// @param source The source, its slot set.
/// @param own The sound's own level, oct and fns.
/// @details Call it after the call that queued the sound: a play queued on the slot later takes it from the source. One
/// source a slot.
///
/// ### Example
/// @code{.c}
/// static scsp_place_source_t source = { .slot = 4, .near_distance = FIX16(1.0), .far_distance = FIX16(20.0) };
/// const scsp_sound_play_t own = { .level = 16 };
/// scsp_place_source_attach(&source, &own);
/// @endcode
void scsp_place_source_attach(scsp_place_source_t *source, const scsp_sound_play_t *own);

/// @brief Once a frame: works out every source and queues what changed since the last time, the levels, pans and
/// pitches in one scsp_sound_changes_set(), and then each send that changed, a command each.
/// @param listener Who listens.
/// @param sources The sources. One with no slot is passed over, as is one whose slot was given to another sound, or
/// scsp_sound_init() taken back: it has no slot from then on.
/// @param count How many, 32 at most.
/// @return SCSP_SOUND_OK; SCSP_SOUND_ERROR_ARGUMENT for more than 32 or NULL; SCSP_SOUND_ERROR_NOT_LOADED; or
/// SCSP_SOUND_ERROR_QUEUE_FULL, and then what wasn't queued is worked out and queued the next time.
/// @details Nothing changed, nothing is queued. A sound that ended by itself (one pass) isn't known to have: its changes
/// write a silent slot, and the next play on it sets its own. A slot with a feed of short blocks doesn't take a pitch that
/// changes every frame (scsp_sound_feed_short_alloc()): leave sound_speed at 0 for those.
///
/// ### Example
/// @code{.c}
/// static scsp_place_source_t sources[8];
/// const scsp_place_listener_t listener = { .right = { .x = FIX16(1.0) } };
/// int32_t err = scsp_place_sources_update(&listener, sources, 8);
/// if (err == SCSP_SOUND_ERROR_QUEUE_FULL) {
/// 	return; // the next frame's go instead
/// }
/// @endcode
int32_t scsp_place_sources_update(const scsp_place_listener_t *listener, scsp_place_source_t *sources, uint32_t count);

__END_DECLS

#endif /* !_JANUS_SCSP_PLACE_H_ */
