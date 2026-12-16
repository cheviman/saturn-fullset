/**
 *    Name:         list.h
 *    Description:  What the discs of the library's callers of a full frame list share (#823, #824): filling the
 *                  list, waiting for the V-blank-in that runs it, and checking VDP1 and VDP2 VRAM a longword at a
 *                  time, through the B-bus's 32-bit access.
 *    Version:      0.1.0
 *    Created:      16-12-2026
 *    Modified:     16-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef DMA_LIST_LIST_H
#define DMA_LIST_LIST_H

#include <janus.h>

#include <stdbool.h>
#include <stdint.h>

/* Where the copies that take the list's room go: VDP2 VRAM's bank A0, which no check of these discs reads */
#define FILL_VRAM (VDP2_VRAM_ADDR(0, 0x03000))
/* What a VRAM region holds until a copy reaches it */
#define GUARD32 (0xEEEEEEEEUL)

static uint32_t _fill_src;

/* Waits for the V-blank-in that runs the list: vdp2_sync_wait returns after vdp_sync.c's V-blank-in handler, which
 * runs the list and waits for its end */
static void __unused
_frame_end(void)
{
	vdp2_sync();
	vdp2_sync_wait();
}

/* Takes the list's room up to room copies of it. Interrupts must be masked, so it stays taken until they aren't */
static void __unused
_list_fill(uint32_t room)
{
	while ((vdp_dma_count_get() + room) < vdp_dma_capacity_get()) {
		(void)vdp_dma_enqueue((void *)FILL_VRAM, &_fill_src, sizeof(_fill_src));
	}
}

static void __unused
_vram_guard(uintptr_t vram, uint32_t bytes)
{
	volatile uint32_t * const p = (volatile uint32_t *)vram;

	for (uint32_t i = 0; i < (bytes / 4); i++) {
		p[i] = GUARD32;
	}
}

static bool __unused
_vram_guarded(uintptr_t vram, uint32_t bytes)
{
	const volatile uint32_t * const p = (const volatile uint32_t *)vram;

	for (uint32_t i = 0; i < (bytes / 4); i++) {
		if (p[i] != GUARD32) {
			return false;
		}
	}

	return true;
}

/* src is __aligned(4) */
static bool __unused
_vram_same(uintptr_t vram, const void *src, uint32_t bytes)
{
	const volatile uint32_t * const p = (const volatile uint32_t *)vram;
	const uint32_t * const s = (const uint32_t *)src;

	for (uint32_t i = 0; i < (bytes / 4); i++) {
		if (p[i] != s[i]) {
			return false;
		}
	}

	return true;
}

#endif /* !DMA_LIST_LIST_H */
