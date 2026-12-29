/**
 *    Name:         program_run.c
 *    Description:  A program in the place of the one that runs, from the PC (#1076) or from the disc (#1138): what the
 *                  running one started is stopped, and program_jump.sx puts the new one in its place and starts it
 *    Version:      0.2.0
 *    Created:      27-12-2026
 *    Modified:     28-12-2026 (0.2.0: from pc_link_run.c, for program_exec() too: a list of moves, the picture kept, and
 *                  the SCSP's slots keyed off, #1138)
 *    Author:       Sebastian Toyos
 *
 *    The new program finds the machine as near to how the BIOS starts one as this one can leave it: interrupts masked and
 *    their vectors the BIOS's, no DMA, no timer, the slave and the sound CPU stopped, no slot sounding, the VDP1 not
 *    drawing. Not as the BIOS left it: the VDPs' memories and registers, sound memory, and work RAM the program doesn't
 *    cover. Janus's own start (sys/init.h) sets the chips and clears the VDPs' memories. The drive is left as it is: a
 *    program of the same disc reads on, and one that wants it stopped stops it.
 */

#include <assert.h>
#include <stdint.h>
#include <string.h>

#include <cpu/cache.h>
#include <cpu/dmac.h>
#include <cpu/frt.h>
#include <cpu/intc.h>
#include <cpu/map.h>
#include <cpu/ubc.h>
#include <cpu/wdt.h>

#include <scu/dma.h>
#include <scu/dsp.h>
#include <scu/ic.h>

#include <smpc/smc.h>

#include <scsp.h>
#include <vdp.h>

#include <cpu-internal.h>

#include "sys/program-internal.h"

typedef void (*jump_t)(const program_move_t *moves, uint32_t entry) __noreturn;

// The TRAPA gdb's stub plants (pc_link-internal.h's PC_LINK_GDB_TRAPA_VECTOR).
#define GDB_TRAPA_VECTOR	32

// The VDP1's erase colour, EWDR (ST-013-R3 4.4, p. 46): 0, a transparent dot.
#define ERASE_TRANSPARENT	0x0000

// program_jump.sx: position independent, and nothing it uses is in the program.
extern const uint8_t __program_jump[];
extern const uint8_t __program_jump_end[];

// The CPU's exceptions Janus takes (cpu_init.c, cpu_ubc.c, crash.c).
static const uint8_t _exceptions[] = {
	CPU_INTC_INTERRUPT_ILLEGAL_INSTRUCTION, CPU_INTC_INTERRUPT_ILLEGAL_SLOT, CPU_INTC_INTERRUPT_CPU_ADDRESS_ERROR,
	CPU_INTC_INTERRUPT_DMA_ADDRESS_ERROR, CPU_INTC_INTERRUPT_NMI, CPU_INTC_INTERRUPT_UBC
};

static void
_vectors_give_back(void)
{
	// Every one, claimed or not: the BIOS's call puts its own handler where there is none (cpu/intc.h).
	for (uint32_t i = 0; i < sizeof(_exceptions); i++) {
		cpu_intc_ihr_clear(_exceptions[i]);
		cpu_intc_ihr_clear(_exceptions[i] + CPU_INTC_INTERRUPT_SLAVE_BASE);
	}

	cpu_intc_ihr_clear(GDB_TRAPA_VECTOR);

	for (uint32_t vector = CPU_INTC_INTERRUPT_SCI_ERI; vector <= CPU_INTC_INTERRUPT_DIVU_OVFI; vector++) {
		cpu_intc_ihr_clear(vector);
		cpu_intc_ihr_clear(vector + CPU_INTC_INTERRUPT_SLAVE_BASE);
	}

	for (uint32_t vector = SCU_IC_INTERRUPT_VBLANK_IN; vector <= SCU_IC_INTERRUPT_SPRITE_END; vector++) {
		scu_ic_ihr_clear(vector);
	}
}

// With the sound CPU stopped nothing else ends a note: a looped one would sound until the new program's own driver starts,
// for good in a program with none.
static void
_slots_key_off(void)
{
	for (uint32_t slot = 0; slot < SCSP_SLOT_COUNT; slot++) {
		scsp_slot_kyonb_set(slot, false);
	}

	scsp_slot_kyonex_execute();
}

void
__program_run(const program_run_t *run)
{
	volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

	cpu_intc_mask_set(15);
	scu_ic_mask_set(SCU_IC_MASK_ALL);

	// The slave first: it may be what starts the rest again.
	smpc_smc_sshoff_call();
	__cpu_dual_slave_stopped();

	scu_dma_stop();
	scu_dsp_program_stop();
	cpu_dmac_stop();
	cpu_dmac_disable();

	if (run->picture_kept) {
		// Stopped as below, the VDP1 erases the frame buffer in every field with the colour it was last given, which
		// may cover the VDP2's screens.
		MEMORY_WRITE(16, VDP1(EWDR), ERASE_TRANSPARENT);
	}
	vdp1_env_stop();
	smpc_smc_sndoff_call();
	_slots_key_off();

	cpu_ubc_stack_guard_clear();
	// The FRT's three interrupts (TIER, 11.2.4, p. 300) and the watchdog's count (WTCSR's TME, 12.2.2, p. 319).
	cpu_ioregs->tier = 0x01;
	cpu_ioregs->wtcsrw = CPU_WDT_WTCSR(0x18);

	_vectors_give_back();

	const size_t code_size = (size_t)(__program_jump_end - __program_jump);
	const uint32_t room = (uint32_t)(uintptr_t)run->room & ~CPU_CACHE_THROUGH;
	program_move_t * const moves = (program_move_t *)(CPU_CACHE_THROUGH | (room + PROGRAM_ROOM_CODE_SIZE));
	uint32_t count = 0;

	assert(code_size <= PROGRAM_ROOM_CODE_SIZE);

	(void)memcpy((void *)(CPU_CACHE_THROUGH | room), __program_jump, code_size);

	for (uint32_t i = 0; i < PROGRAM_MOVES_MAX; i++) {
		const program_move_t * const move = &run->moves[i];

		if (move->size != 0) {
			moves[count].to = CPU_CACHE_THROUGH | move->to;
			moves[count].from = (move->from == 0) ? 0 : (CPU_CACHE_THROUGH | move->from);
			moves[count].size = move->size;
			count++;
		}
	}
	moves[count].size = 0;

	const uint32_t entry = run->entry;

	// The cache may have lines of what room held.
	cpu_cache_purge();

	((jump_t)room)(moves, entry);
}
