/**
 *    Name:         scu_ic.c
 *    Description:  Setting and getting an SCU interrupt's handler: the BIOS calls an entry of scu_ic_entries.sx, which
 *                  keeps MACH and MACL, and the entry calls the program's handler (#424).
 *    Version:      0.1.0
 *    Created:      03-12-2026
 *    Modified:     03-12-2026
 *    Author:       Sebastian Toyos
 */

#include <sys/cdefs.h>

#include <assert.h>
#include <stddef.h>
#include <stdint.h>

#include <cpu/intc.h>

#include <scu/ic.h>

// The vectors with an entry: the ones scu_ic_interrupt_t names, VBLANK-IN to sprite end.
#define VECTOR_FIRST	SCU_IC_INTERRUPT_VBLANK_IN
#define VECTOR_LAST	SCU_IC_INTERRUPT_SPRITE_END
#define VECTOR_COUNT	(VECTOR_LAST - VECTOR_FIRST + 1)

// The BIOS's calls (scu/ic.h has the disassembly of the first): its table of handlers, by vector.
#define BIOS_IHR_SET	0x06000300
#define BIOS_IHR_GET	0x06000304

// The SR mask that holds every interrupt off.
#define MASK_ALL	15

// Read by scu_ic_entries.sx's common part, by vector: each entry is the handler the program set.
scu_ic_ihr_t __scu_ic_handlers[VECTOR_COUNT];

// scu_ic_entries.sx's entries, by vector.
extern const scu_ic_ihr_t __scu_ic_entries[VECTOR_COUNT];

static inline void __always_inline
_bios_ihr_set(scu_ic_interrupt_t vector, scu_ic_ihr_t ihr)
{
	__register uint32_t * const bios_address = (uint32_t *)BIOS_IHR_SET;

	((void (*)(uint32_t, void (*)(void)))*bios_address)(vector, ihr);
}

static inline scu_ic_ihr_t __always_inline
_bios_ihr_get(scu_ic_interrupt_t vector)
{
	__register uint32_t * const bios_address = (uint32_t *)BIOS_IHR_GET;

	return ((void (*(*)(uint32_t))(void))*bios_address)(vector);
}

void
scu_ic_ihr_set(scu_ic_interrupt_t vector, scu_ic_ihr_t ihr)
{
	assert((vector >= VECTOR_FIRST) && (vector <= VECTOR_LAST));

	const uint32_t index = vector - VECTOR_FIRST;
	const uint8_t sr_mask = cpu_intc_mask_get();

	// Both together: an interrupt between the two would call an entry with no handler, or the one before.
	cpu_intc_mask_set(MASK_ALL);
	__scu_ic_handlers[index] = ihr;
	// With no handler the BIOS puts its own default one, as before.
	_bios_ihr_set(vector, (ihr != NULL) ? __scu_ic_entries[index] : NULL);
	cpu_intc_mask_set(sr_mask);
}

scu_ic_ihr_t
scu_ic_ihr_get(scu_ic_interrupt_t vector)
{
	assert((vector >= VECTOR_FIRST) && (vector <= VECTOR_LAST));

	const uint32_t index = vector - VECTOR_FIRST;
	const scu_ic_ihr_t ihr = _bios_ihr_get(vector);

	// What was set without scu_ic_ihr_set() (the BIOS's default, or a BIOS call of the program's own) is the BIOS's.
	return (ihr == __scu_ic_entries[index]) ? __scu_ic_handlers[index] : ihr;
}
