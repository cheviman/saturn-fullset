/**
 *    Name:         ic.h
 *    Description:  Stands in for Janus's scu/ic.h when the SMPC peripheral parser is built on the PC
 *                  (smpc_test): only what smpc_peripheral_init() calls, with Janus's values, so the test
 *                  gets the System Manager handler it installs and calls it as the interrupt would.
 *    Version:      0.2.0
 *    Created:      20-11-2026
 *    Modified:     03-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SMPC_TEST_SCU_IC_H
#define SMPC_TEST_SCU_IC_H

#include <stdint.h>

// The values of Janus's scu/ic.h; the test only checks that the handler goes to this vector.
typedef enum scu_ic_interrupt {
	SCU_IC_INTERRUPT_SYSTEM_MANAGER = 0x47
} scu_ic_interrupt_t;

typedef enum scu_ic_mask {
	SCU_IC_MASK_NONE		= 0x00000000,
	SCU_IC_MASK_SYSTEM_MANAGER	= 0x00000080,
	SCU_IC_MASK_ALL			= 0x0000BFFF
} scu_ic_mask_t;

// IST's System Manager bit, which the VBLANK-IN path resets when it drops a lost INTBACK (#443)
typedef enum scu_ic_status_reg {
	SCU_IC_IST_NONE			= 0x00000000,
	SCU_IC_IST_SYSTEM_MANAGER	= 0x00000080
} scu_ic_status_reg_t;

typedef void (*scu_ic_ihr_t)(void);

// smpc_test.c defines them: the first keeps the handler, the second does nothing (no interrupt
// controller on the PC; the test calls the handler itself).
void scu_ic_ihr_set(scu_ic_interrupt_t vector, scu_ic_ihr_t ihr);
void scu_ic_mask_chg(uint32_t and_mask, uint32_t or_mask);
// smpc_test.c defines it as nothing: the test never runs the VBLANK-IN path that calls it
void scu_ic_status_chg(uint32_t and_mask, uint32_t or_mask);

#endif
