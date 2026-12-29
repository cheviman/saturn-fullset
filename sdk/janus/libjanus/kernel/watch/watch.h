/**
 *    Name:         watch.h
 *    Description:  A watch for waits that never end (#1203): which wait each SH-2 is in, on the screen or to the
 *                  program's own function, when the program stands still
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 *
 *    A wait that never ends leaves the last picture on the screen, and there is nothing to look at: the crash screen
 *    comes up for an exception or a failed assert, and a wait is neither. The program turns the watch on with
 *    watch_start() and says it is alive once a frame with watch_alive(). From the V-blank-in interrupt, after as many
 *    fields as watch_config_t says with no sign of life, the program's function is called, or else a screen comes up
 *    with what each SH-2 was waiting for and the state of the queues. A sector that comes counts as a sign of life, so a
 *    slow read is not a hang.
 *
 *    Each SH-2 has one name, of the wait it is in. Janus's own waits that can last name themselves (a job of the slave's
 *    or the DSP's, a read, a VDP1 list's drawing, a VDP2 commit, a frame, the DMAs); the program names its own with
 *    watch_wait_begin() and watch_wait_end(), or WATCH_SCOPE(). scu_dsp_program_end_wait() has no name: with one, a
 *    program with no watch came out with other code.
 *
 *    With no watch_start() in the program, nothing of this is in it: watch_wait_begin(), watch_wait_end() and
 *    watch_progress() are weak and empty, and LTO takes their calls out (tests/watch).
 *
 *    What it can't see: a wait made with the V-blank-in masked (cpu_intc_mask_set() at 15, or one in that interrupt's
 *    handler or above), and a program whose own V-blank-in handler took the vector after watch_start().
 */

#ifndef _JANUS_WATCH_H_
#define _JANUS_WATCH_H_

/// @file
/// @brief A watch for waits that never end: which wait each SH-2 is in, when the program stands still.

#include <stdbool.h>
#include <stdint.h>

#include <sys/cdefs.h>

__BEGIN_DECLS

/// @defgroup WATCH Watch for waits that never end
/// @{

/// @brief The fields with no sign of life after which the watch fires, when the program gives none: 20 seconds at 60 Hz.
/// @details A console's drive takes some to the first load of a scene (OutRunners, hang.c).
#define WATCH_FIELDS_DEFAULT	1200U

/// @brief What the watch knows when it fires.
typedef struct watch_report {
	/// @brief The wait the master is in, or NULL for none.
	const char *master;
	/// @brief The wait the slave is in, or NULL for none.
	const char *slave;
	/// @brief The fields with no sign of life.
	uint32_t fields;
	/// @brief All of the report, as the screen says it: lines of up to 40 columns, but for a long name.
	const char *text;
} watch_report_t;

/// @brief Called from the V-blank-in interrupt, at its level, when the watch fires.
/// @details When it returns the watch counts from 0 again: a function that wants the program stopped stops it.
typedef void (*watch_stands_t)(const watch_report_t *report, void *work);

/// @brief What watch_start() takes.
typedef struct watch_config {
	/// @brief Fields with no sign of life, or 0 for @ref WATCH_FIELDS_DEFAULT.
	uint32_t fields;
	/// @brief The program's function, or NULL: the watch's screen, which stops the program.
	watch_stands_t stands;
	/// @brief What stands is given as its second argument.
	void *work;
} watch_config_t;

/// @brief Turns the watch on, in the master's V-blank-in interrupt, after the handler that is there.
/// @details Once Janus has started, on the master.
/// @param config The fields and the function, or NULL for the defaults.
///
/// ### Example
/// @code{.c}
/// extern void frame_draw(void);
///
/// watch_start(NULL);
///
/// while (true) {
/// 	watch_alive();
/// 	frame_draw();
/// 	vdp2_sync();
/// 	vdp2_sync_wait();
/// }
/// @endcode
extern void watch_start(const watch_config_t *config);
/// @brief Turns it off, if the V-blank-in's handler is still the watch's.
///
/// ### Example
/// @code{.c}
/// watch_stop();
/// @endcode
extern void watch_stop(void);
/// @brief The program goes on. Once a frame, and in its pause once a field.
///
/// ### Example
/// @code{.c}
/// watch_alive();
/// @endcode
extern void watch_alive(void);

/// @brief The SH-2 that calls it goes into a wait.
/// @param name What it waits for, a string that stays where it is.
/// @return The name that was there, for watch_wait_end(), so that a wait inside another one, or in an interrupt, gives
/// it back.
///
/// ### Example
/// @code{.c}
/// extern volatile bool song_ready;
///
/// const char * const outer = watch_wait_begin("the song's first block");
///
/// while (!song_ready) {
/// }
/// watch_wait_end(outer);
/// @endcode
extern const char *watch_wait_begin(const char *name);
/// @brief The SH-2 that calls it is out of its wait.
/// @param outer What watch_wait_begin() returned.
///
/// ### Example
/// @code{.c}
/// const char * const outer = watch_wait_begin("the menu's pictures");
///
/// vdp2_sync();
/// vdp2_sync_wait();
/// watch_wait_end(outer);
/// @endcode
extern void watch_wait_end(const char *outer);
/// @brief A sign of life that isn't a frame's: a sector that came (Janus's reads call it).
///
/// ### Example
/// @code{.c}
/// extern bool level_part_load(void);
///
/// while (level_part_load()) {
/// 	watch_progress();
/// }
/// @endcode
extern void watch_progress(void);

/// @cond
static inline void __always_inline
__watch_scope_end(const char *const *outer)
{
	watch_wait_end(*outer);
}
/// @endcond

/// @brief Names the SH-2's wait until the end of the block it is in.
/// @param name What it waits for, a string that stays where it is.
#define WATCH_SCOPE(name)							\
	const char *const __watch_outer __unused				\
	    __attribute__((cleanup(__watch_scope_end))) = watch_wait_begin(name)

/// @}

__END_DECLS

#endif /* !_JANUS_WATCH_H_ */
