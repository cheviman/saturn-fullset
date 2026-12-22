/**
 *    Name:         smpc.c
 *    Description:  SGL's calls to the SMPC (#932): the peripheral ports' registers and slRequestCommand, from
 *                  spec/sgl/peripheral.md
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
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
 * //? With the INTBACK cancelled SGL writes 01 to EXLE at every frame, once for each port the program reads, over what
 * slSetPortExt1 and slSetPortExt2 set (peripheral.md, slSetPortSelect1). What for isn't known, so whether it is a
 * choice of SGL's or an error isn't either: not done here, and EXLE keeps what the program set. */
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
 * //? SMPC_SETMEM and SMPC_SETTIM go out in SGL (17 and 16), but where it takes their parameters from isn't measured,
 * and they write the console's settings and clock: refused here, with nothing sent, rather than sent with values made
 * up. */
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

bool
slRequestCommand(uint8_t command, uint8_t wait)
{
	if ((command >= SMPC_CMDMAX) || (_requests[command].kind == REQUEST_NONE)) {
		return SGL_REFUSED;
	}

	if (_requests[command].kind == REQUEST_INTBACK) {
		/* No command of its own: INTBACK's 10 goes on (peripheral.md). SMPC_GETPER starts it again after
		 * slIntBackCancel. //? What each changes in what the INTBACK asks for isn't measured: by its name,
		 * SMPC_GETSTS has the next one ask for the SMPC's status, which Smpc_Status then holds; after
		 * slIntBackCancel the request waits for an INTBACK. */
		if (command == SMPC_GETSTS) {
			smpc_peripheral_intback_status_request();
		} else {
			smpc_peripheral_intback_enable(true);
		}

		return SGL_TAKEN;
	}

	const cpu_smpc_cmd_t smc = (cpu_smpc_cmd_t)_requests[command].command;

	if (smpc_peripheral_intback_enabled()) {
		/* With SMPC_WAIT it is refused (3, 4, 5, 6, 11 and 12 measured; //? the others aren't). Without, the call
		 * writes nothing and the command goes out before the next INTBACK. //? What SGL does with a second one
		 * asked for in the same frame isn't measured: Janus sends one a field, in order, and past
		 * SMPC_SMC_QUEUE_COUNT waiting it is refused. */
		if (wait != SMPC_NO_WAIT) {
			return SGL_REFUSED;
		}

		return smpc_smc_queue(smc, NULL, 0) ? SGL_TAKEN : SGL_REFUSED;
	}

	/* After slIntBackCancel it goes to COMREG in the call (2, 3, 4, 11 and 12 measured; //? the others, and SMPC_WAIT,
	 * which by its name waits for the command to end, aren't). */
	smpc_smc_send(smc, NULL, 0);

	if (wait != SMPC_NO_WAIT) {
		smpc_smc_wait();
	}

	return SGL_TAKEN;
}
