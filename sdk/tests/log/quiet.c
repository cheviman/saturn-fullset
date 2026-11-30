/**
 *    Name:         quiet.c
 *    Description:  A program whose log lines are all below its threshold (#26): built with LOG_LEVEL error its
 *                  binary must be the one of the same program with no calls (QUIET_EMPTY), and libjanus's log.o
 *                  must not be in its map; with LOG_LEVEL trace, the control, both must be there
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

volatile int quiet_counter;

#if !defined(QUIET_EMPTY)
// Out of line: a call that an argument's evaluation left in the program couldn't be folded away.
static int __noinline
_step(void)
{
	quiet_counter++;

	return quiet_counter;
}
#endif

void
main(void)
{
#if !defined(QUIET_EMPTY)
	log_warn("quiet line for warn %d", _step());
	log_info("quiet line for info %d", _step());
	log_debug("quiet line for debug %d", _step());
	log_trace("quiet line for trace %d", _step());
#endif

	while (true) {
		quiet_counter++;
	}
}
