/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _CPU_INTERNAL_H_
#define _CPU_INTERNAL_H_

#include <scu-internal.h>

#include <cpu/map.h>
#include <cpu/registers.h>

extern void __cpu_init(void);
extern void __cpu_divu_init(void);
extern void __cpu_dual_restart(void);
extern void __cpu_dmac_init(void);
extern void __cpu_sci_init(void);
extern void __cpu_sci_stdio_init(void);
/* The user break controller of the CPU that calls it: its stack guard on channel A (cpu_ubc.c, #194) */
extern void __cpu_ubc_init(void);

/* The exception screen, which ends in abort() (cpu_init.c) */
extern void __exception_assert(const cpu_registers_t * restrict regs, const char * restrict exception_name);

#endif /* !_CPU_INTERNAL_H_ */
