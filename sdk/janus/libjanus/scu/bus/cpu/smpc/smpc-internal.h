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
#include <smpc/smc.h>
#include <smpc/peripheral.h>
#include <smpc/rtc.h>
#include <smpc/smem.h>

#include <stdbool.h>

/* One try at taking the SMPC for a command without writing it (smpc_smc.c, #745): SF read and, when it reads 0, set to
 * 1 for the caller, with this CPU's interrupts masked and the other CPU kept out by a TAS.B lock. spin true waits
 * while the other CPU holds the lock (for its take, or for a whole command it holds, smpc_smc_hold()), with this
 * CPU's interrupts as they are; false gives up then, or while a hold of this CPU's own waits for its result (the
 * VBLANK-IN handler's one try). true when SF read 0 and is now the caller's, who writes the parameters and COMREG
 * next.
 *
 * It gives this CPU's interrupts back before it returns, so a handler of this CPU's that sends a command before the
 * caller's COMREG write waits for good for an SF no command will clear (#779). Only a caller whose interrupts are
 * masked through that write uses it, as smpc_peripheral.c's VBLANK-IN handler's are at its level 15; a program sends
 * with smpc_smc_send() or smpc_smc_hold() (smpc/smc.h), which write the command under the take's own mask. Not in the
 * public headers for that window (#806). */
extern bool smpc_smc_claim(bool spin);

/* Whether smpc_smc_queue() holds a command, and the oldest one sent, or all of them (smpc_smc_queue_config_set()): from
 * the VBLANK-IN's handler, before the field's INTBACK (smpc_peripheral.c, #932), its interrupts at level 15. The send
 * waits, for SMC_QUEUE_WAIT_US at most, for each command to end, so the INTBACK can go in the same field. With the SMPC
 * taken it stays queued for the next field. */
extern bool __smpc_smc_queued(void);
extern void __smpc_smc_queue_send(void);

/* A command from a stop that takes the machine as it is (kernel/reset-internal.c, #1204): this CPU's interrupts masked,
 * and anything going on. Never waits for good: an INTBACK left between its batches, which the SMPC's handler will not
 * answer now, is broken off, and a lock the other CPU doesn't give back is taken from it. Returns with the command
 * ended and the lock free. */
extern void __smpc_smc_stop_send(cpu_smpc_cmd_t command);

/* IOSEL and EXLE are one write-only register each, a bit a port (ST-169-R1, p. 7), with two sides that set them: the
 * program (smpc/port.h) and the collection's guns (smpc_peripheral.c). Each side's bits are kept and the register gets
 * both (smpc_port.c, #932). */
extern void __smpc_port_init(void);
extern void __smpc_port_guns_iosel(uint8_t bits);
extern void __smpc_port_guns_exle(uint8_t bits);

/* The ports the program reads itself (smpc_port_direct_set()), a bit a port. */
extern uint8_t __smpc_port_direct(void);

/* What smpc_wheel_force.c needs of the collection (#1071): the function called at the end of the SMPC's interrupt once an
 * INTBACK's collection is whole, when no INTBACK holds the ports, NULL until a program asks for a force, so that a
 * program with none doesn't link it; and how many collections the program has taken (smpc_peripheral_process()), which
 * says that it goes on. */
extern void (*volatile __smpc_port_turn)(void);
extern volatile uint8_t __smpc_peripheral_takes;

/* The SATURN peripheral ID of what each port has directly on it, by the newest whole collection, taken by the program or
 * not; ID_UNCONNECTED for a port with nothing, a multitap, a device the SMPC doesn't know, or that wasn't in the INTBACK
 * (0-byte mode). For __smpc_port_turn. */
extern void __smpc_peripheral_direct_ids(uint8_t ids[MAX_PORTS]);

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

/* How many times smpc_rtc_settime_call has set the clock, uncached for both CPUs: time() carries a second it read on by
 * CLOCK_MONOTONIC, but not past a clock set since (libc/sys/time.c, #1012). */
extern volatile uint32_t __smpc_rtc_sets;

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
