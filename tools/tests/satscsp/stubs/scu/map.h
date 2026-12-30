/**
 *    Name:         scu/map.h
 *    Description:  The SCSP's registers and sound RAM as arrays of the PC's, for reference.c (#1240)
 *    Version:      0.1.0
 *    Created:      30-12-2026
 *    Modified:     30-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef REFERENCE_SCU_MAP_H
#define REFERENCE_SCU_MAP_H

#include <stdint.h>

extern uint16_t reference_registers[];
extern uint16_t reference_sound_ram[];

#define SCSP(off)		((uintptr_t)reference_registers + (off))
#define SOUND_RAM(off)		((uintptr_t)reference_sound_ram + (off))

#endif
