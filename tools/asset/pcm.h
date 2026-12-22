/**
 *    Name:         pcm.h
 *    Description:  satasset's pcm format (#84): a WAV into the PCM samples an SCSP slot reads from sound
 *                  memory (pcm.c).
 *    Version:      0.2.0
 *    Created:      21-11-2026
 *    Modified:     22-12-2026 (--rate, --loss, --silence and --loop, #974)
 *    Author:       Sebastian Toyos
 */

#ifndef SATASSET_PCM_H
#define SATASSET_PCM_H

#include <stdint.h>

// The format's name on satasset's command line and in saturn_add_asset's FORMAT.
#define PCM_FORMAT "pcm"

// satasset's main for the pcm format, with satasset's own arguments (argv[1] is PCM_FORMAT): returns the
// process's exit code, 0 written, 1 the input could not be converted, 2 a usage error.
int pcm_main(int argc, char **argv);

// The OCT (as its 4-bit field) and the FNS that play a source of this rate, 44100 Hz or less, at its own rate
// (ST-077-R2 p. 73-74): the qoa format's too (#50).
void pcm_pitch_of(uint32_t rate, unsigned *oct, unsigned *fns);

#endif
