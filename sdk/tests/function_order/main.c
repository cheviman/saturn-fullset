/**
 *    Name:         main.c
 *    Description:  sdk/tests/function_order's resident program (#703): reads the overlay that holds the 3D demo and
 *                  libmic3d, and runs it.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <assert.h>

#include <janus.h>
#include <mm/overlay.h>

// samples/demo3d's user_init and main, in the overlay under these names (CMakeLists.txt). demo3d_run doesn't return.
extern void demo3d_setup(void);
extern void demo3d_run(void);

void
main(void)
{
	// Read before mic3d_init(), which the demo calls: nothing of libmic3d's points into the region yet.
	const int ret = overlay_load("DRAW");
	assert(ret == 0);
	(void)ret;

	// The demo's user_init, which the start would call before the overlay is in.
	demo3d_setup();
	demo3d_run();
}
