/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

/**
 *    Name:         scsp_init.c
 *    Description:  scsp_init(): the SH-2 takes the SCSP from the sound CPU, for a program that writes its
 *                  registers itself (scsp/slot.h, scsp/control.h).
 *    Version:      0.1.0
 *    Created:      08-12-2026
 *    Modified:     08-12-2026
 *    Author:       Sebastian Toyos
 *
 *    libyaul's 7895ade4 ("Improve support for SCSP", Hywel Andrews, MIT), taken into Janus (#496) without its wait:
 *    upstream spins 500,000 times after SNDOFF in case the 68000 finishes a bus cycle after the SMPC's command
 *    ends, a time nobody measured. ST-169-R1 (p. 26, SNDOFF) gives the command's time as at least 30 us and its
 *    longest as "XXX", and the command has ended when SF reads 0 (p. 13, Table 2.4's type B), which
 *    smpc_smc_sndoff_call() waits for. //? Whether the 68000 can still write after that isn't measured;
 *    scsp_sound_init() writes sound memory right after the same call, and plays on the console (#106).
 */

#include <scsp.h>

#include <smpc/smc.h>

#include "scsp-internal.h"

void
scsp_init(void)
{
	/* The BIOS's sound driver runs on the 68000 and writes the SCSP's registers and sound memory: it stops first */
	smpc_smc_sndoff_call();

	__scsp_init();
}

void
__scsp_init(void)
{
	/* No interrupt of the SCSP's reaches either CPU, and none waits: the stopped driver's are not the program's */
	scsp_scieb_set(0);
	scsp_mcieb_set(0);
	scsp_scire_set(SCSP_INT_ALL);
	scsp_mcire_set(SCSP_INT_ALL);
}
