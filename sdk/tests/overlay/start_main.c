/**
 *    Name:         start_main.c
 *    Description:  The resident code of the overlay test's programs whose overlay defines what runs before a load
 *                  (#1218). Under START_MAIN the overlay's main is the only one; the control, START_OK, calls into its
 *                  overlay.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stddef.h>
#include <stdlib.h>

#include <watch.h>

#include <mm/overlay.h>

extern int start_value(void);

#if defined(START_OK)
extern void *start_run(size_t size);
#endif

#if !defined(START_MAIN)
int
main(void)
{
	if (overlay_load("START") != 0) {
		return 1;
	}

#if defined(START_OK)
	return (start_run(16) == NULL);
#elif defined(START_MALLOC)
	/* The resident code's own call: without #1218 it goes to the overlay's malloc */
	return (malloc(16) == NULL);
#elif defined(START_WATCH_PROGRESS)
	watch_progress();

	return start_value();
#else
	return start_value();
#endif
}
#endif
