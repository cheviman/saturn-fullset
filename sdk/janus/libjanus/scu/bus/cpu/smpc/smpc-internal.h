/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#ifndef _SMPC_INTERNAL_H_
#define _SMPC_INTERNAL_H_

#include <scu-internal.h>

#include <smpc/map.h>
#include <smpc/peripheral.h>
#include <smpc/rtc.h>
#include <smpc/smem.h>

extern smpc_time_t __smpc_time;

/* SMEM1-4 as the last INTBACK status read them (smpc_peripheral.c), and whether one has (#38). */
extern uint8_t __smpc_smem[SMPC_SMEM_SIZE];
extern bool __smpc_smem_read;

extern smpc_peripheral_port_t __smpc_peripheral_ports[];

//ok, 08-12-2026
/* The two pad button bytes every digital, analog, racing and keyboard format starts with, a button 0 when pushed and
 * 1 when released (ST-169-R1 tables 3.10, 3.11 and 3.13, pp.76-79): the getters turn them around, and the parser
 * gives a peripheral with no previous INTBACK on its connector these bytes released (#467). */
#define SMPC_PAD_BUTTON_BYTES           2
#define SMPC_PAD_BUTTON_BYTE_RELEASED   0xFF

extern void __smpc_init(void);

#endif /* !_SMPC_INTERNAL_H_ */
