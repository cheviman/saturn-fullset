/**
 *    Name:         quiet.c
 *    Description:  programs_refused's other program (#1138): it asks for no message, so it can't be left one
 *    Version:      0.1.0
 *    Created:      28-12-2026
 *    Modified:     28-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdio.h>

#include <janus.h>

// Longer than refused.c's program, so that this one goes over the start of that one's heap.
static volatile uint8_t _long[0x10000] = { 1 };

void
main(void)
{
	(void)_long[0];
	printf("quiet: started\n");
	while (true) {
	}
}
