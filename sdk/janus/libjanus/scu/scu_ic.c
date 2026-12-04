/**
 *    Name:         scu_ic.c
 *    Description:  Setting and getting an SCU interrupt's handler: the BIOS calls an entry of scu_ic_entries.sx, which
 *                  keeps MACH and MACL, and the entry calls the program's handler (#424). The vectors are the SCU's
 *                  own interrupts and the A-Bus's external ones (#425).
 *    Version:      0.3.0
 *    Created:      03-12-2026
 *    Modified:     03-12-2026
 *    Author:       Sebastian Toyos
 */

#include <sys/cdefs.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <cpu/intc.h>

#include <scu/ic.h>

#include <crash/crash-internal.h>

// The vectors with an entry: VBLANK-IN to the A-Bus's external interrupt 15, 40H-5FH, one table for them all. Two in
// the middle, 4EH and 4FH, are no interrupt (SCU User's Manual, Table 2.1, p.27): their entries are never set.
#define VECTOR_FIRST	SCU_IC_INTERRUPT_VBLANK_IN
#define VECTOR_LAST	SCU_IC_INTERRUPT_EXTERNAL_15
#define VECTOR_COUNT	(VECTOR_LAST - VECTOR_FIRST + 1)

// What a vector refused says, after the vector and before the function that refused it.
#define VECTOR_REFUSED	" is not one of scu_ic_interrupt_t's (SCU User's Manual, Table 2.1, p.27), in "

// __scu_ic_refuse's arguments, by their registers
#define ARG_VECTOR	4
#define ARG_FUNC	5

// The BIOS's calls (scu/ic.h has the disassembly of the first): its table of handlers, by vector.
#define BIOS_IHR_SET	0x06000300
#define BIOS_IHR_GET	0x06000304

// The SR mask that holds every interrupt off.
#define MASK_ALL	15

// Read by scu_ic_entries.sx's common part, by vector: each entry is the handler the program set.
scu_ic_ihr_t __scu_ic_handlers[VECTOR_COUNT];

// scu_ic_entries.sx's entries, by vector.
extern const scu_ic_ihr_t __scu_ic_entries[VECTOR_COUNT];

// scu_ic_refuse.sx: stops the program with its caller's registers, which __crash_scu_ic_refuse is given.
extern void __noreturn __scu_ic_refuse(uint32_t vector, const char *func);

static void
_refused_title_put(const crash_t *crash, crash_puts_t puts)
{
	const uint32_t * const args = crash->regs.r;

	puts("Vector refused: ");
	__crash_hex_put(args[ARG_VECTOR], puts);
	puts("H");
	puts(VECTOR_REFUSED);
	puts((const char *)args[ARG_FUNC]);
	puts("\n");
}

// From scu_ic_refuse.sx, with the registers as they are at the call. __used: only that file names it.
void __noreturn __used
__crash_scu_ic_refuse(const cpu_registers_t *regs)
{
	__crash(regs, _refused_title_put, NULL, CRASH_AT_CALL);
}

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

// The vector's place in the tables. One with no place stops the program in every build, one with NDEBUG too, where an
// assert would be gone and the handler written past the table (#425). Not through __assert_func: a program built with
// NDEBUG has no trace of libjanus's asserts (tests/log.py's noassert build), and this is no assert.
static uint32_t
_index_get(uint32_t vector, const char *func)
{
	const bool internal = (vector >= SCU_IC_INTERRUPT_VBLANK_IN) && (vector <= SCU_IC_INTERRUPT_SPRITE_END);
	const bool external = (vector >= SCU_IC_INTERRUPT_EXTERNAL_00) && (vector <= SCU_IC_INTERRUPT_EXTERNAL_15);

	if (!internal && !external) {
		__scu_ic_refuse(vector, func);
	}

	return vector - VECTOR_FIRST;
}

void
scu_ic_ihr_set(scu_ic_interrupt_t vector, scu_ic_ihr_t ihr)
{
	const uint32_t index = _index_get(vector, __func__);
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
	const uint32_t index = _index_get(vector, __func__);
	const scu_ic_ihr_t ihr = _bios_ihr_get(vector);

	// What was set without scu_ic_ihr_set() (the BIOS's default, or a BIOS call of the program's own) is the BIOS's.
	return (ihr == __scu_ic_entries[index]) ? __scu_ic_handlers[index] : ihr;
}
