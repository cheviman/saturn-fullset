/**
 *    Name:         sgl.c
 *    Description:  sdk/tests/high_stack's program on the SGL face (#1128): libsgl's start gives main a stack whose end
 *                  one of its constructors sets, after the heap is made. The heap must be there all the same: a first
 *                  version of #1128 lowered it to that end while it was still NULL, and malloc gave nothing.
 *    Version:      0.1.0
 *    Created:      28-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdio.h>
#include <stdlib.h>

#include <sgl.h>

int
main(void)
{
	void * const block = malloc(64);

	// The start leaves the chips as they were (sys/init.h's SYS_START_CHIPS_LEFT): SGL starts them.
	slInitSystem(0, NULL, 1);
	printf("high_stack: malloc %08lX\n", (unsigned long)block);
	printf("high_stack: end\n");

	while (1) {
		slSynch();
	}

	return 0;
}
