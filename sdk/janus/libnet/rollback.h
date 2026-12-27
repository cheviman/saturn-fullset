/**
 *    Name:         rollback.h
 *    Description:  Rollback (#47): a game of two machines that runs each frame at once with the other player's buttons
 *                  guessed, and goes back and plays the frames again when the guess was wrong
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The method is the one GGPO made known (T. Cannon, 2006; https://github.com/pond3r/ggpo, MIT). Nothing here is its code: its
 *    pieces are for a PC's threads and sockets.
 *
 *    THE GAME gives three things: the memory that is its state, a function that plays one frame of the rules with the two
 *    players' buttons, and one that sends a packet to the other machine. Both machines call rollback_frame() once a frame with
 *    their own player's buttons. The rules must depend on that memory and those buttons alone: no clock, no pad, no
 *    disc, and a random number's seed is state too.
 *
 *    WHAT THE OTHER'S LAG DOES: a frame is played as if the other player held what he held last. When his buttons come and
 *    weren't those, the state before that frame is put back and every frame since is played again, in the time of one. So it
 *    costs a state's copy each frame, and up to `frames` copies and frames of the rules in a bad one. Past `frames` with no news
 *    of the other, the game waits.
 *
 *    THE PACKETS carry every input the other hasn't said it has, so a lost one is made good by the next with no resend, and
 *    one repeated or out of order changes nothing. A datagram socket is what they are for.
 */

#ifndef _LIBNET_ROLLBACK_H_
#define _LIBNET_ROLLBACK_H_

/// @file
/// @brief Rollback for a game of two machines: the state saved, the other's buttons guessed and the frames played again.

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/// @defgroup ROLLBACK Rollback
/// @{

/// @brief The players: one at each machine.
#define ROLLBACK_PLAYERS	2
/// @brief The most frames that may be played on a guess.
#define ROLLBACK_FRAMES_MAX	12
/// @brief The most frames an input may be held back.
#define ROLLBACK_DELAY_MAX	8
/// @brief Every how many frames the two states are compared.
#define ROLLBACK_CHECK_FRAMES	16
/// @brief The largest packet, bytes.
#define ROLLBACK_PACKET_SIZE	(24 + (4 * 64))

/// @brief A piece of the game's state.
typedef struct rollback_region {
	/// Where it is.
	void *address;
	/// Its bytes.
	uint32_t size;
} rollback_region_t;

/// @brief What the game gives.
typedef struct rollback_config {
	/// The state: everything the rules read and write. It must live as long as the match.
	const rollback_region_t *regions;
	/// How many regions.
	uint32_t regions_count;
	/// Room for the saved states, rollback_memory_size() bytes at a multiple of 4.
	void *memory;
	/// The bytes there.
	uint32_t memory_size;
	/// The most frames played on a guess, up to ROLLBACK_FRAMES_MAX. With 0 nothing is guessed: each frame waits for the
	/// other's buttons.
	uint32_t frames;
	/// The frames each input is held back, at both ends the same, up to ROLLBACK_DELAY_MAX: what it hides of the lag is not
	/// played again.
	uint32_t delay;
	/// This machine's player, 0 or 1, and the other machine's the other.
	uint32_t player;
	/// Plays a frame of the rules. `again` says that the frame was already played and shown: its sounds were heard.
	void (*step)(void *work, const uint32_t inputs[ROLLBACK_PLAYERS], bool again);
	/// Sends a packet to the other machine. It may be lost.
	void (*send)(void *work, const uint8_t *bytes, uint32_t size);
	/// The pointer both are given.
	void *work;
} rollback_config_t;

/// @brief What happened since the start.
typedef struct rollback_counts {
	/// Frames played, each counted once.
	uint32_t frames;
	/// Calls that played none: the other was too far behind, or this end was ahead.
	uint32_t waits;
	/// Times the state went back.
	uint32_t returns;
	/// Frames played again.
	uint32_t again;
	/// The longest return, frames.
	uint32_t longest;
} rollback_counts_t;

/// @brief A match. Its members are the library's.
typedef struct rollback {
	/// @cond
	rollback_config_t config;
	uint32_t state_size;
	uint32_t slots;
	uint32_t frame;			// The next to play
	uint32_t known;			// The other's inputs that came: every frame under it
	uint32_t wrong;			// The first frame played on a wrong guess, or FRAME_NONE
	uint32_t acked;			// This player's inputs the other has: every frame under it
	uint32_t checked;		// The last frame compared
	uint32_t checks[4];		// By the frame over ROLLBACK_CHECK_FRAMES
	uint32_t checks_frame[4];
	uint32_t skipped;		// The last frame waited at to let the other come up
	uint32_t apart;			// The first frame found different, or FRAME_NONE
	int32_t ahead;			// The other's, as it said
	int32_t lead;			// How far this end is past the other, averaged
	uint32_t inputs[ROLLBACK_PLAYERS][64];
	rollback_counts_t counts;
	/// @endcond
} rollback_t;

/// @brief The bytes the saved states take.
/// @param regions The state's pieces.
/// @param regions_count How many.
/// @param frames The most frames played on a guess.
/// @return The bytes for rollback_config_t.memory.
///
/// ### Example
/// @code{.c}
/// static struct { int16_t x[2]; } match;
/// static uint32_t states[64];
/// const rollback_region_t regions[] = {{&match, sizeof(match)}};
///
/// assert(rollback_memory_size(regions, 1, 8) <= sizeof(states));
/// @endcode
uint32_t rollback_memory_size(const rollback_region_t *regions, uint32_t regions_count, uint32_t frames);

/// @brief Starts a match, at frame 0. The state must be the same at both ends already.
/// @param rollback The match.
/// @param config What the game gives.
/// @return False with a config that can't be: no memory for the states, or too many frames.
///
/// ### Example
/// @code{.c}
/// static struct { int16_t x[2]; } _match;
/// static uint32_t _states[64];
/// static const rollback_region_t _regions[] = {{&_match, sizeof(_match)}};
/// static rollback_t _rollback;
///
/// static void
/// _step(void *work, const uint32_t inputs[ROLLBACK_PLAYERS], bool again)
/// {
/// 	_match.x[0] += (inputs[0] != 0);
/// 	_match.x[1] += (inputs[1] != 0);
/// }
///
/// static void
/// _send(void *work, const uint8_t *bytes, uint32_t size)
/// {
/// 	// send() on the socket of the other console
/// }
///
/// void
/// match_start(uint32_t player)
/// {
/// 	const rollback_config_t config = {
/// 		.regions = _regions, .regions_count = 1, .memory = _states, .memory_size = sizeof(_states),
/// 		.frames = 8, .delay = 1, .player = player, .step = _step, .send = _send
/// 	};
///
/// 	_match.x[0] = _match.x[1] = 0;
/// 	rollback_start(&_rollback, &config);
/// }
/// @endcode
bool rollback_start(rollback_t *rollback, const rollback_config_t *config);

/// @brief Takes a packet of the other machine's.
/// @param rollback The match.
/// @param bytes The packet.
/// @param size Its bytes.
/// @return False when it isn't one.
///
/// ### Example
/// @code{.c}
/// #include <sys/socket.h>
///
/// void
/// packets_receive(rollback_t *rollback, int fd)
/// {
/// 	uint8_t bytes[ROLLBACK_PACKET_SIZE];
/// 	ssize_t size;
///
/// 	while ((size = recv(fd, bytes, sizeof(bytes), MSG_DONTWAIT)) > 0) {
/// 		rollback_receive(rollback, bytes, (uint32_t)size);
/// 	}
/// }
/// @endcode
bool rollback_receive(rollback_t *rollback, const uint8_t *bytes, uint32_t size);

/// @brief One frame: corrects what was guessed wrong, plays the frame and sends this player's buttons.
/// @param rollback The match.
/// @param input This machine's player's buttons, as the game packs them.
/// @return False when it played none, as the other is behind: the game draws the same again, and the input is lost.
///
/// ### Example
/// @code{.c}
/// #include <net.h>
///
/// void
/// match_frame(rollback_t *rollback, uint32_t buttons)
/// {
/// 	net_poll();
/// 	// rollback_receive() with each packet that came
/// 	rollback_frame(rollback, buttons);
/// 	// and the state, drawn
/// }
/// @endcode
bool rollback_frame(rollback_t *rollback, uint32_t input);

/// @brief Whether the two machines' states came apart: a piece of the state isn't in the regions, or the rules read
/// something that isn't the state.
/// @param rollback The match.
/// @param frame Where the frame found goes, a multiple of ROLLBACK_CHECK_FRAMES. NULL when it doesn't matter.
/// @return True when a state both ends had whole was different.
///
/// ### Example
/// @code{.c}
/// void
/// match_check(const rollback_t *rollback)
/// {
/// 	uint32_t frame;
///
/// 	if (rollback_apart(rollback, &frame)) {
/// 		dbgio_printf("the match came apart before frame %lu\n", frame);
/// 	}
/// }
/// @endcode
bool rollback_apart(const rollback_t *rollback, uint32_t *frame);

/// @brief The match's counts.
/// @param rollback The match.
/// @return They, until the next call.
///
/// ### Example
/// @code{.c}
/// uint32_t
/// frames_again(const rollback_t *rollback)
/// {
/// 	return rollback_counts_get(rollback)->again;
/// }
/// @endcode
const rollback_counts_t *rollback_counts_get(const rollback_t *rollback);

/// @}

#ifdef __cplusplus
}
#endif

#endif /* !_LIBNET_ROLLBACK_H_ */
