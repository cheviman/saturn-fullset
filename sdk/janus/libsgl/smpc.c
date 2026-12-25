/**
 *    Name:         smpc.c
 *    Description:  SGL's calls to the SMPC (#932): the peripheral ports' registers and slRequestCommand, from
 *                  spec/sgl/peripheral.md
 *    Version:      0.2.0
 *    Created:      21-12-2026
 *    Modified:     25-12-2026 (0.2.0: the queue of 31, and SMPC_GETSTS and SMPC_GETPER for every INTBACK, #948)
 *    Author:       Sebastian Toyos
 *
 *    The registers are Janus's smpc/port.h, and a command is Janus's: in the call (smpc_smc_send) or, with the
 *    INTBACK running, before the next one (smpc_smc_queue). What is SGL's here is when a call is refused and what each
 *    argument means. slIntBackCancel and slCheckIntBackSet are system.c's.
 *
 *    A refused call gives FFFFFFFF in R0 in SGL and a taken one 0 (records/smpc_ports.txt); here R0 is a C bool's 1
 *    and 0, the prototype interface.json gives, as slCheckIntBackSet's.
 */

#include <stdbool.h>
#include <stdint.h>

#include <smpc.h>

#include "include/sl_def.h"

#define SGL_PORT_1	1
#define SGL_PORT_2	2

/* What the calls return. */
#define SGL_TAKEN	false
#define SGL_REFUSED	true

uint8_t
slGetPortData1(void)
{
	/* The register as it reads. //? Whether SGL clears bit 7, which read 0 in every measurement, isn't measured. */
	return smpc_port_data_get(SGL_PORT_1);
}

uint8_t
slGetPortData2(void)
{
	return smpc_port_data_get(SGL_PORT_2);
}

void
slSetPortData1(uint8_t data)
{
	/* In the call, with the INTBACK running or not; the 7 low bits (peripheral.md, slSetPortData1). */
	smpc_port_data_set(SGL_PORT_1, data);
}

void
slSetPortData2(uint8_t data)
{
	smpc_port_data_set(SGL_PORT_2, data);
}

/* The directions and the selects are refused while the INTBACK runs, writing nothing (peripheral.md, slSetPortDir1 and
 * slSetPortSelect1): the SMPC may be reading the port. The latch isn't. */
static bool
_direction_set(uint8_t port, uint8_t outputs)
{
	if (smpc_peripheral_intback_enabled()) {
		return SGL_REFUSED;
	}

	smpc_port_direction_set(port, outputs);

	return SGL_TAKEN;
}

/* SMPC_SH2_DIRECT is the program's; any other value is the SMPC's (1, 2 and FF measured).
 * A direct port whose last status was a Stunner's has its gun read at each V-blank-in (smpc_peripheral_guns_auto_set,
 * which slInitSystem turns off), as SGL does for Smpc_Peripheral. SGL writes EXLE, the gun's latch, for a direct port
 * with no gun too (peripheral.md, slSetPortSelect1), over what slSetPortExt1 and slSetPortExt2 set: here only with one,
 * so EXLE keeps what the program set for anything else. */
static bool
_select_set(uint8_t port, uint8_t select)
{
	if (smpc_peripheral_intback_enabled()) {
		return SGL_REFUSED;
	}

	smpc_port_direct_set(port, (select == SMPC_SH2_DIRECT));

	return SGL_TAKEN;
}

bool
slSetPortDir1(uint8_t outputs)
{
	return _direction_set(SGL_PORT_1, outputs);
}

bool
slSetPortDir2(uint8_t outputs)
{
	return _direction_set(SGL_PORT_2, outputs);
}

bool
slSetPortSelect1(uint8_t select)
{
	return _select_set(SGL_PORT_1, select);
}

bool
slSetPortSelect2(uint8_t select)
{
	return _select_set(SGL_PORT_2, select);
}

bool
slSetPortExt1(uint8_t latch)
{
	/* SMPC_EXL_ENA turns it on, any other value off (1 and 2 measured); the other port's stays. */
	smpc_port_latch_set(SGL_PORT_1, (latch == SMPC_EXL_ENA));

	return SGL_TAKEN;
}

bool
slSetPortExt2(uint8_t latch)
{
	smpc_port_latch_set(SGL_PORT_2, (latch == SMPC_EXL_ENA));

	return SGL_TAKEN;
}

/* What a first argument of slRequestCommand asks for: an SMPC command, one of the two INTBACK's, or nothing. */
typedef enum {
	REQUEST_NONE,
	REQUEST_COMMAND,
	REQUEST_INTBACK
} request_kind_t;

typedef struct {
	request_kind_t kind;
	uint8_t command;
} request_t;

/* By enum SmpcCommand (peripheral.md's table). The clock changes are refused there: ST-169-R1 leaves them to the boot
 * ROM's routine (pp. 30 and 31).
 * SMPC_SETMEM and SMPC_SETTIM go out in SGL (17 and 16) with the parameters Smpc_Status holds. They write the console's
 * own settings and clock: a stated difference (docs/decisions.md, #948), refused here with nothing sent. A program that
 * means to has Janus's smpc_smc_send() and smpc_rtc_settime_call(). */
static const request_t _requests[SMPC_CMDMAX] = {
	[SMPC_MSHON] = { REQUEST_COMMAND, SMPC_SMC_MSHON },
	[SMPC_SSHON] = { REQUEST_COMMAND, SMPC_SMC_SSHON },
	[SMPC_SSHOFF] = { REQUEST_COMMAND, SMPC_SMC_SSHOFF },
	[SMPC_SNDON] = { REQUEST_COMMAND, SMPC_SMC_SNDON },
	[SMPC_SNDOFF] = { REQUEST_COMMAND, SMPC_SMC_SNDOFF },
	[SMPC_CDON] = { REQUEST_COMMAND, SMPC_SMC_CDON },
	[SMPC_CDOFF] = { REQUEST_COMMAND, SMPC_SMC_CDOFF },
	[SMPC_SYSRES] = { REQUEST_COMMAND, SMPC_SMC_SYSRES },
	[SMPC_CKC352] = { REQUEST_NONE, 0 },
	[SMPC_CKC320] = { REQUEST_NONE, 0 },
	[SMPC_NMIREQ] = { REQUEST_COMMAND, SMPC_SMC_NMIREQ },
	[SMPC_RESENA] = { REQUEST_COMMAND, SMPC_SMC_RESENAB },
	[SMPC_RESDIS] = { REQUEST_COMMAND, SMPC_SMC_RESDISA },
	[SMPC_GETSTS] = { REQUEST_INTBACK, 0 },
	[SMPC_GETPER] = { REQUEST_INTBACK, 0 },
	[SMPC_SETMEM] = { REQUEST_NONE, 0 },
	[SMPC_SETTIM] = { REQUEST_NONE, 0 }
};

/* Room for SGL's 31 commands (peripheral.md, slRequestCommand). At a V-blank SGL sends the first, and with the master's
 * FRC at 8000H or more every one that waits, so a program sees about 9 frames of one and 9 of all of them. Here all of
 * them in each frame: the order is the same, none goes later than SGL's, and none SGL takes is refused. */
#define SGL_QUEUE_COUNT	31

static void
_queue_prepare(void)
{
	static smpc_smc_queue_entry_t entries[SGL_QUEUE_COUNT];
	static const smpc_smc_queue_config_t config = { .entries = entries, .count = SGL_QUEUE_COUNT, .all = true };
	static bool ready = false;

	if (!ready) {
		ready = smpc_smc_queue_config_set(&config);
	}
}

bool
slRequestCommand(uint8_t command, uint8_t wait)
{
	if ((command >= SMPC_CMDMAX) || (_requests[command].kind == REQUEST_NONE)) {
		return SGL_REFUSED;
	}

	if (_requests[command].kind == REQUEST_INTBACK) {
		/* No command of its own, nor a place in the queue: what every INTBACK from the next one on asks for, the
		 * SMPC's status too, which fills Smpc_Status in each one, or the peripherals alone. Either starts the
		 * INTBACK again after slIntBackCancel. */
		if (!slCheckIntBackSet()) {
			/* What the last INTBACK before slIntBackCancel read is old by now: the entries wait for a new one, as
			 * SGL's (records/smpc_entries.txt: the guns' at f 12, not f 11). */
			(void)smpc_peripheral_process();
		}

		smpc_peripheral_intback_status_every_set(command == SMPC_GETSTS);
		smpc_peripheral_intback_enable(true);

		return SGL_TAKEN;
	}

	const cpu_smpc_cmd_t smc = (cpu_smpc_cmd_t)_requests[command].command;

	if (smpc_peripheral_intback_enabled()) {
		/* With SMPC_WAIT it is refused (3, 4, 5, 6, 11 and 12 measured; //? the others aren't). Without, the call
		 * writes nothing and the command goes out before the next INTBACK, after the ones asked for before it; with
		 * SGL_QUEUE_COUNT waiting it is refused. */
		if (wait != SMPC_NO_WAIT) {
			return SGL_REFUSED;
		}

		_queue_prepare();

		return smpc_smc_queue(smc, NULL, 0) ? SGL_TAKEN : SGL_REFUSED;
	}

	/* After slIntBackCancel it goes to COMREG in the call, once SF is 0, and with SMPC_WAIT the call returns when SF is 0
	 * again (2, 3, 4, 11 and 12 measured; //? the others aren't). */
	smpc_smc_send(smc, NULL, 0);

	if (wait != SMPC_NO_WAIT) {
		smpc_smc_wait();
	}

	return SGL_TAKEN;
}
