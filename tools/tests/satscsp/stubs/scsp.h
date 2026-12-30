/**
 *    Name:         scsp.h
 *    Description:  What scsp_cd_level.c takes of Janus's scsp.h, for reference.c to compile it on the PC (#1240)
 *    Version:      0.1.0
 *    Created:      30-12-2026
 *    Modified:     30-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef REFERENCE_SCSP_H
#define REFERENCE_SCSP_H

#include <stdint.h>

#define SCSP_SOUND_OK			0
#define SCSP_SOUND_ERROR_ARGUMENT	(-1)
#define SCSP_SOUND_ERROR_NOT_READY	(-2)

/* The ring and the DSP's stop: reference.c answers for the hardware in them. */
uint16_t scsp_rbl_rbp_pack(uint8_t rbl, uint32_t address);
void scsp_rbl_rbp_set(uint16_t word);
void scsp_dsp_stop(void);

#endif
