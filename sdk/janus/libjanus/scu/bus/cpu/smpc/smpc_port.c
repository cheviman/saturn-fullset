/**
 *    Name:         smpc_port.c
 *    Description:  The peripheral ports' own registers, PDR, DDR, IOSEL and EXLE (ST-169-R1, 1.2, pp. 6 to 9), for the
 *                  program (smpc/port.h) and for the collection's guns (smpc_peripheral.c) (#932)
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 */

#include <assert.h>
#include <stdint.h>

#include <cpu/intc.h>
#include <cpu/instructions.h>

#include <smpc/map.h>
#include <smpc/peripheral.h>
#include <smpc/port.h>

#include "smpc-internal.h"

/* Who set the bits of IOSEL and EXLE: neither side's writes take the other's away. */
typedef enum {
	PORT_SIDE_PROGRAM,
	PORT_SIDE_GUNS,
	PORT_SIDE_COUNT
} port_side_t;

static volatile uint8_t _iosel[PORT_SIDE_COUNT];
static volatile uint8_t _exle[PORT_SIDE_COUNT];

#define PORT_BIT(port)	(1U << ((port) - 1U))

/* The kept bits and the register change together: the VBLANK-IN's handler (level 15) sets the guns'. */
static void
_bits_set(volatile uint8_t *kept, port_side_t side, uint8_t mask, uint8_t bits, uint32_t reg)
{
	const uint8_t level = cpu_intc_mask_get();

	cpu_intc_mask_set(CPU_INTC_PRIORITY_VBLANK_IN);
	kept[side] = (uint8_t)((kept[side] & ~mask) | (bits & mask));
	MEMORY_WRITE(8, reg, kept[PORT_SIDE_PROGRAM] | kept[PORT_SIDE_GUNS]);
	cpu_intc_mask_set(level);
}

static inline void
_port_assert(uint8_t port __unused)
{
	assert((port >= 1) && (port <= MAX_PORTS));
}

uint8_t
smpc_port_data_get(uint8_t port)
{
	_port_assert(port);

	return MEMORY_READ(8, (port == 1) ? SMPC(PDR1) : SMPC(PDR2));
}

void
smpc_port_data_set(uint8_t port, uint8_t data)
{
	_port_assert(port);
	MEMORY_WRITE(8, (port == 1) ? SMPC(PDR1) : SMPC(PDR2), data & SMPC_PORT_PINS);
}

void
smpc_port_direction_set(uint8_t port, uint8_t outputs)
{
	_port_assert(port);
	MEMORY_WRITE(8, (port == 1) ? SMPC(DDR1) : SMPC(DDR2), outputs & SMPC_PORT_PINS);
}

void
smpc_port_direct_set(uint8_t port, bool direct)
{
	_port_assert(port);
	_bits_set(_iosel, PORT_SIDE_PROGRAM, PORT_BIT(port), direct ? PORT_BIT(port) : 0, SMPC(IOSEL1));
}

void
smpc_port_latch_set(uint8_t port, bool on)
{
	_port_assert(port);
	_bits_set(_exle, PORT_SIDE_PROGRAM, PORT_BIT(port), on ? PORT_BIT(port) : 0, SMPC(EXLE1));
}

void
__smpc_port_init(void)
{
	for (uint32_t side = 0; side < PORT_SIDE_COUNT; side++) {
		_bits_set(_exle, (port_side_t)side, UINT8_MAX, 0, SMPC(EXLE1));
		_bits_set(_iosel, (port_side_t)side, UINT8_MAX, 0, SMPC(IOSEL1));
	}
}

void
__smpc_port_guns_iosel(uint8_t bits)
{
	_bits_set(_iosel, PORT_SIDE_GUNS, UINT8_MAX, bits, SMPC(IOSEL1));
}

void
__smpc_port_guns_exle(uint8_t bits)
{
	_bits_set(_exle, PORT_SIDE_GUNS, UINT8_MAX, bits, SMPC(EXLE1));
}

uint8_t
__smpc_port_direct(void)
{
	return _iosel[PORT_SIDE_PROGRAM];
}
