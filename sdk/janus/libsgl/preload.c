/**
 *    Name:         preload.c
 *    Description:  What libsgl's start file does before SGL's start (#269): the BSS, the master's thread-local
 *                  block, Janus's heap and the constructors, touching no chip
 *    Version:      0.1.1
 *    Created:      28-11-2026
 *    Modified:     29-11-2026
 *    Author:       Sebastian Toyos
 *
 *    SaturnRingLib's start file zeroes the BSS and runs the constructors before SGL's start, and nothing between it
 *    and main accesses a chip register (system.md, "What SGL's start does before main", #260). Janus's __sys_init
 *    does these too, and then starts every chip and clears VDP1 VRAM, both frame buffers, color RAM and VDP2 VRAM
 *    (kernel/sys/init.c, vdp_init.c), which SGL keeps as the BIOS left them: so libsgl's programs don't run it, and
 *    slInitSystem starts Janus's chips without the clears (system.c).
 *
 *    Two of these are Janus's, not SGL's: the thread-local block (picolibc's state, Janus's #48) and the heap's
 *    pools (Janus's malloc), both in work RAM. They are here, before the constructors, because a constructor may
 *    allocate or set errno.
 *
 *    The thread-local block goes where SGL's start points GBR (start.sx), MasterStack, in the system area above
 *    the stack: picolibc's _set_tls puts GBR at the block less janus-tls.x's ___sh32_tls_tcb_offset (bfd's SH TLS
 *    offset, docs/decisions.md), so the block starts that far above MasterStack. Given MasterStack itself, GBR was
 *    060FFBF8 here and 060FFC00 at main, and a thread-local variable read 00000000, not its initializer (sgl_system's
 *    start disc, #269). //? SGL's own variables live in that 1 KB too (system.md, #257: VDP2_EXTEN at 060FFCC2),
 *    and what of it SGL itself uses is not measured.
 */

#include <stdint.h>
#include <stdlib.h>

#include <picotls.h>

#include "include/sl_def.h"
#include "sgl_layout.h"

void _sgl_preload(void);

/* Janus's heap (kernel/mm/internal.c), ending where SGL's system area starts (system.md, "The memory map": the
 * heap runs to __heap_end, the system area's start), not at the end of work RAM, where the master's stack and its
 * thread-local block are. A function of its own, not a link symbol for __mm_init's end: with the end a symbol,
 * every Janus program's tlsf_pool_create grew by 0x18 bytes, the pool's size no longer a constant (#269). */
extern void __mm_init_heap_end(void *end);

/* crti.o's and crtn.o's, with crtbegin.o's and crtend.o's parts between (sgl-main.specs, as janus-main.specs) */
extern void _init(void);
extern void _fini(void);

void
_sgl_preload(void)
{
	extern uint32_t __bss_start[];
	extern uint32_t __bss_end[];

	for (volatile uint32_t *bss = __bss_start; bss < __bss_end; bss++) {
		*bss = 0;
	}

	extern char __sh32_tls_tcb_offset[];

	void * const tls = (void *)((uintptr_t)MasterStack + (uintptr_t)__sh32_tls_tcb_offset);

	_init_tls(tls);
	_set_tls(tls);

	__mm_init_heap_end((void *)SGL_SYSTEM_START);

	/* As __sys_init: _fini to atexit before _init, so exit runs the static objects' destructors before _fini's
	 * .dtors (kernel/sys/init.c, #48) */
	atexit(_fini);
	_init();
}
