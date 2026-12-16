/**
 *    Name:         frt.h
 *    Description:  Stands in for Janus's cpu/frt.h when the SMPC peripheral parser is built on the PC
 *                  (smpc_test): the FRC count and the counts in a millisecond that the INTBACK after the
 *                  VBLANK-IN callbacks (#835) reads. The PC has no SH-2 FRT, and the test never runs that
 *                  VBLANK-IN path: sdk/tests/intback_after.py checks it on the emulator.
 *    Version:      0.1.0
 *    Created:      16-12-2026
 *    Modified:     16-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SMPC_TEST_CPU_FRT_H
#define SMPC_TEST_CPU_FRT_H

#include <stdint.h>

// smpc_test.c defines them: both read 0, Janus's "FRT on an external clock", so a run of that path waits no hold
uint16_t cpu_frt_count_get(void);
uint16_t cpu_frt_count_1ms_get(void);

#endif
