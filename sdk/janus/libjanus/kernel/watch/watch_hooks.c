/**
 *    Name:         watch_hooks.c
 *    Description:  What Janus's waits call (#1203), empty: watch.c's, in a program with the watch, take their place
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Weak definitions and not weak references: a reference costs its test at every wait in every program, while LTO
 *    inlines an empty definition that nothing overrides, and the call and its name are gone (tests/watch).
 */

#include <stddef.h>

#include <watch.h>

__weak const char *
watch_wait_begin(const char *name __unused)
{
	return NULL;
}

__weak void
watch_wait_end(const char *outer __unused)
{
}

__weak void
watch_progress(void)
{
}
