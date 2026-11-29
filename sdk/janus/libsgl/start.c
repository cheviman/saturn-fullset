/**
 *    Name:         start.c
 *    Description:  What a libsgl program does between its first instruction and SGL's start (#269): the BSS
 *                  zeroed, the C runtime's state, the constructors; no chip register touched
 *    Version:      0.1.0
 *    Created:      28-11-2026
 *    Modified:     28-11-2026
 *    Author:       Sebastian Toyos
 *
 *    A program on libsgl starts as one linked with SGL does (spec/sgl/system.md, "What SGL's start does before
 *    main", #260): SaturnRingLib's start file zeroes the BSS, installs the work area and runs the constructors,
 *    then SGL's start sets R15, SR and GBR and goes to main, and nothing touches a chip register or clears any
 *    other memory before main. slInitSystem does the rest. Janus's own start (kernel/sys/init.c) is not this:
 *    before main it initializes VDP1 and VDP2 and clears VDP1 VRAM, both frame buffers, VDP2 VRAM and color RAM
 *    (vdp_init.c), which SGL leaves as the BIOS had them (system.md, "The state slInitSystem and the frames
 *    leave", #255). So a libsgl program links libsgl's start in place of Janus's (sgl-main.specs): sgl-crt0.sx,
 *    this file, then sgl_start.sx, and the Janus pieces libsgl uses start in slInitSystem (system.c).
 *
 *    What runs here is what needs no chip: the BSS, the master's thread-local block, the heap, the constructors.
 */

#include <stdint.h>
#include <stdlib.h>

#include <sys/cdefs.h>

#include <picotls.h>

#include "include/sl_def.h"

/* GBR at main (system.md, #260: 060FFC00 at main). SGL keeps its own variables from there up; libsgl keeps
 * none there, so the master's thread-local block goes there, where GBR points (picolibc's state, errno among
 * it, is thread-local at GBR on the SH, docs/decisions.md). sgl-start.x checks at link time that the block
 * fits below the end of work RAM. //? Whether SGL's GBR follows MasterStack or is fixed is not separated: with
 * SaturnRingLib's defaults both are 060FFC00. The measured value, fixed. Also in sgl_start.sx and
 * sgl-start.x. */
#define SGL_START_GBR		0x060FFC00

/* kernel/mm/internal.c: Janus's heap, ending where the program says (#269). */
extern void __mm_init_heap_end(void *end);

/* SGL's start (sgl_start.sx). */
extern void __sgl_start(void) __noreturn;

void __sgl_preload(void) __noreturn;

static void _bss_clear(void);
static void _tls_init(void);

void __noreturn
__sgl_preload(void)
{
	/* crti.o's and crtn.o's, with crtbegin.o's and crtend.o's parts between (janus-main.specs, #48) */
	extern void _init(void);
	extern void _fini(void);

	_bss_clear();
	_tls_init();

	/* The heap from the end of the program to TransList, where the system area starts (system.md, "The memory
	 * map": __heap_end 060FB800, then TransList and the master's stack). Janus's own heap runs to the end of
	 * work RAM, over the stack at MasterStack. */
	__mm_init_heap_end((void *)TransList);

	/* As Janus's start does (init.c): _fini to atexit first, so exit runs the static objects' destructors
	 * before .dtors; then _init, the .eh_frame tables and the .ctors list (#48). */
	atexit(_fini);
	_init();

	__sgl_start();
}

/* As Janus's _bss_clear (init.c): 16 bytes at a time, from ___bss_start to ___bss_end, both 16-aligned
 * (janus.x). */
static void
_bss_clear(void)
{
	extern uint32_t __bss_start[];
	extern uint32_t __bss_end[];

	for (uint32_t *bss_ptr = __bss_start; bss_ptr < __bss_end; ) {
		*bss_ptr++ = 0x00000000;
		*bss_ptr++ = 0x00000000;
		*bss_ptr++ = 0x00000000;
		*bss_ptr++ = 0x00000000;
	}
}

/* The master's thread-local block where GBR points at main: picolibc's _set_tls puts GBR at the block less
 * janus-tls.x's ___sh32_tls_tcb_offset (bfd's SH TLS offset, docs/decisions.md), so the block starts that far
 * above SGL_START_GBR. The slave's block stays Janus's, __slave_tls in the BSS (cpu_dual.c). */
static void
_tls_init(void)
{
	extern char __sh32_tls_tcb_offset[];

	void * const block = (void *)(SGL_START_GBR + (uintptr_t)__sh32_tls_tcb_offset);

	_init_tls(block);
	_set_tls(block);
}
