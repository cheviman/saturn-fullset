/**
 *    Name:         pc_link_run.c
 *    Description:  A program from the PC in the place of the one that runs (#1076): what the running one started is
 *                  stopped, and pc_link_jump.sx copies what is staged and starts it
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The new program finds the machine as near to how the BIOS starts one as this one can leave it: interrupts masked and
 *    their vectors the BIOS's, no DMA, no timer, the slave and the sound CPU stopped, the VDP1 not drawing. Not as the
 *    BIOS left it: the VDPs' memories and registers, sound memory, and work RAM the program doesn't cover. Janus's own
 *    start (sys/init.h) sets the chips and clears the VDPs' memories. The drive is left as it is: a program of the same
 *    disc reads on, and one that wants it stopped stops it.
 */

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

#include <vdp.h>

#include <cpu-internal.h>

#include "pc_link-internal.h"

typedef void (*jump_t)(uint32_t to, uint32_t from, uint32_t words, uint32_t entry) __noreturn;

// pc_link_jump.sx: position independent, and nothing it uses is in the program.
extern const uint8_t __pc_link_jump[];
extern const uint8_t __pc_link_jump_end[];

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

	cpu_intc_ihr_clear(PC_LINK_GDB_TRAPA_VECTOR);

	for (uint32_t vector = CPU_INTC_INTERRUPT_SCI_ERI; vector <= CPU_INTC_INTERRUPT_DIVU_OVFI; vector++) {
		cpu_intc_ihr_clear(vector);
		cpu_intc_ihr_clear(vector + CPU_INTC_INTERRUPT_SLAVE_BASE);
	}

	for (uint32_t vector = SCU_IC_INTERRUPT_VBLANK_IN; vector <= SCU_IC_INTERRUPT_SPRITE_END; vector++) {
		scu_ic_ihr_clear(vector);
	}
}

void
__pc_link_run(const pc_link_core_t *core)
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

	vdp1_env_stop();
	smpc_smc_sndoff_call();

	cpu_ubc_stack_guard_clear();
	// The FRT's three interrupts (TIER, 11.2.4, p. 300) and the watchdog's count (WTCSR's TME, 12.2.2, p. 319).
	cpu_ioregs->tier = 0x01;
	cpu_ioregs->wtcsrw = CPU_WDT_WTCSR(0x18);

	_vectors_give_back();

	uint32_t code = (uint32_t)(uintptr_t)__pc_link_jump;

	if (core->staged_size != 0) {
		// Out of the way of what it copies: the end of the staging buffer, which nothing lands on.
		code = core->staging + core->staging_size;
		(void)memcpy(PC_LINK_AT(code), __pc_link_jump, (size_t)(__pc_link_jump_end - __pc_link_jump));
	}

	// All of it past the cache. An odd size copies one byte more, over the program that ends here.
	((jump_t)(CPU_CACHE_THROUGH | code))(CPU_CACHE_THROUGH | core->staged_address, CPU_CACHE_THROUGH | core->staged_from,
	    (core->staged_size + 1) / 2, core->entry);
}
