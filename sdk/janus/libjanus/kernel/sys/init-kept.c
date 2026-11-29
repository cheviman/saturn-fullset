/**
 *    Name:         init-kept.c
 *    Description:  Janus's chips and state started for a program whose own start ran instead of __sys_init (#269):
 *                  libsgl's, as SGL's start does
 *    Version:      0.1.0
 *    Created:      29-11-2026
 *    Modified:     29-11-2026
 *    Author:       Sebastian Toyos
 *
 *    __sys_init (init.c, the start file init.o) clears the BSS, sets the thread-local block and the heap, starts the
 *    chips, clears VDP1 VRAM, the frame buffers, color RAM and VDP2 VRAM, and runs the constructors, all before main.
 *    SGL's start does none of it before main, and keeps what the BIOS left in VDP1 VRAM and color RAM
 *    (spec/sgl/system.md, "What SGL's start does before main", #260, and "The state slInitSystem and the frames
 *    leave"): so libsgl's programs link no init.o, their start file does the work-RAM part (libsgl's preload.c),
 *    and slInitSystem calls this for the chips. In libjanus.a, not init.o, so that a program without init.o links it.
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
