/**
 *    Name:         init-kept.c
 *    Description:  Janus's chips and state started for a program whose start's description left them (#269, #583):
 *                  SYS_START_CHIPS_LEFT, libsgl's among them, as SGL's start does
 *    Version:      0.2.0
 *    Created:      29-11-2026
 *    Modified:     29-11-2026
 *                  09-12-2026 (0.2.0: the chips a start left are SYS_START_CHIPS_LEFT's, libsgl's start being
 *                  Janus's with SGL's description, #583)
 *    Author:       Sebastian Toyos
 *
 *    __sys_init (init.c, the start file init.o) clears the BSS, sets the thread-local block and the heap, starts the
 *    chips, clears VDP1 VRAM, the frame buffers, color RAM and VDP2 VRAM, and runs the constructors, all before main.
 *    With SYS_START_CHIPS_LEFT (sys/init.h) it starts no chip, and the VDPs' memory stays as the BIOS left it, as
 *    SGL's start does before main and keeps after (spec/sgl/system.md, "What SGL's start does before main", #260,
 *    and "The state slInitSystem and the frames leave"): the program calls this for the chips, libsgl's slInitSystem
 *    among them. The master's exception handlers and on-chip vector numbers are the description's here too
 *    (__cpu_init). In libjanus.a, not init.o, so that init.o holds only what every start runs.
 */

#include <internal.h>
#include <cpu-internal.h>
#include <smpc-internal.h>
#include <vdp-internal.h>

#include <cpu/cache.h>
#include <cpu/intc.h>

void __sys_init_kept(void);

/* What __sys_init does between the constructors' state and main, in the same order, with the VDPs' memory left
 * as it is (__vdp_init_kept, vdp_init.c), and the CPU's interrupts unmasked at the end as __sys_init unmasks them
 * before main. */
void
__sys_init_kept(void)
{
	extern void __vdp_init_kept(void);

	__cpu_init();
	__scu_init();
	__smpc_init();

	__vdp_init_kept();

	cpu_cache_purge();

	cpu_intc_mask_set(0);
}
