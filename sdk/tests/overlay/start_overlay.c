/**
 *    Name:         start_overlay.c
 *    Description:  The overlay START of the overlay test's programs that define what runs before a load (#1218), one
 *                  name in each build (START_<NAME>), which must not link. START_OK, their control: the names are the
 *                  overlay's own (static) or only called, and it links. START_MIXED has its definition in start_asm.sx,
 *                  and START_LIB is user_init in an overlay with a library.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stddef.h>
#include <stdlib.h>

#include <sys/init.h>

/* The resident code's call, so the overlay has something of its own in every build */
int
start_value(void)
{
	return 0;
}

#if defined(START_USER_INIT) || defined(START_LIB)
void
user_init(void)
{
}
#elif defined(START_USER_EARLY_INIT)
void
user_early_init(void)
{
}
#elif defined(START_MAIN)
int
main(void)
{
	return 0;
}
#elif defined(START_SYS_START)
const sys_start_t sys_start = { .chips = SYS_START_CHIPS_STARTED };
#elif defined(START_MALLOC)
void *
malloc(size_t size)
{
	(void)size;

	return NULL;
}
#elif defined(START_WATCH_PROGRESS)
void
watch_progress(void)
{
}
#elif defined(START_OK)
static volatile int _calls;

static void
user_init(void)
{
	_calls++;
}

void *
start_run(size_t size)
{
	user_init();

	return malloc(size);
}
#endif
