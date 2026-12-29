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

#include <stdbool.h>
#include <stdint.h>

#include <sys/cdefs.h>

__BEGIN_DECLS

/* The fields with no sign of life after which the watch fires, when the program gives none: 20 seconds at 60 Hz. A
 * console's drive takes some to the first load of a scene (OutRunners, hang.c) */
#define WATCH_FIELDS_DEFAULT	1200U

/* What the watch knows when it fires */
typedef struct watch_report {
	/* The wait each SH-2 is in, or NULL for none */
	const char *master;
	const char *slave;
	/* The fields with no sign of life */
	uint32_t fields;
	/* All of the report, as the screen says it: lines of up to 40 columns, but for a long name */
	const char *text;
} watch_report_t;

/* Called from the V-blank-in interrupt, at its level, when the watch fires. When it returns the watch counts from 0
 * again: a function that wants the program stopped stops it */
typedef void (*watch_stands_t)(const watch_report_t *report, void *work);

typedef struct watch_config {
	/* Fields with no sign of life, or 0 for WATCH_FIELDS_DEFAULT */
	uint32_t fields;
	/* The program's function, or NULL: the watch's screen, which stops the program */
	watch_stands_t stands;
	void *work;
} watch_config_t;

/* Turns the watch on, in the master's V-blank-in interrupt, after the handler that is there: once Janus has started,
 * on the master. NULL for the defaults */
extern void watch_start(const watch_config_t *config);
/* Turns it off, if the V-blank-in's handler is still the watch's */
extern void watch_stop(void);
/* The program goes on. Once a frame, and in its pause once a field */
extern void watch_alive(void);

/* The SH-2 that calls it goes into a wait: name is what it waits for, a string that stays where it is. Returns the name
 * that was there, for watch_wait_end(), so that a wait inside another one, or in an interrupt, gives it back */
extern const char *watch_wait_begin(const char *name);
extern void watch_wait_end(const char *outer);
/* A sign of life that isn't a frame's: a sector that came (Janus's reads call it) */
extern void watch_progress(void);

static inline void __always_inline
__watch_scope_end(const char *const *outer)
{
	watch_wait_end(*outer);
}

/* The name is the SH-2's wait until the end of the block it is in */
#define WATCH_SCOPE(name)							\
	const char *const __watch_outer __unused				\
	    __attribute__((cleanup(__watch_scope_end))) = watch_wait_begin(name)

__END_DECLS

#endif /* !_JANUS_WATCH_H_ */
