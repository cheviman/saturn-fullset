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

/* The SMPC's clock as the newest complete INTBACK of the peripheral collection gave it, processed or not
 * (smpc_peripheral.c): what time() reads (libc/sys/time.c, #498). NONE when no collection runs (smpc_peripheral_init
 * not called), PENDING until its first INTBACK is complete. */
typedef enum smpc_rtc_latest {
        SMPC_RTC_LATEST_NONE,
        SMPC_RTC_LATEST_PENDING,
        SMPC_RTC_LATEST_READ
} smpc_rtc_latest_t;

extern smpc_rtc_latest_t __smpc_rtc_latest_get(smpc_time_t *time);

/* SMEM1-4 as the last INTBACK status read them (smpc_peripheral.c), and whether one has (#38). */
extern uint8_t __smpc_smem[SMPC_SMEM_SIZE];
extern bool __smpc_smem_read;

extern smpc_peripheral_port_t __smpc_peripheral_ports[];

extern void __smpc_init(void);

#endif /* !_SMPC_INTERNAL_H_ */
