/**
 *    Name:         picture.h
 *    Description:  The frame a VDP2 shows, composed on the PC from its registers, VRAM and color RAM (#1090), for the
 *                  screens samples/pc_link uses; every other mode is refused by name
 *    Version:      0.1.0
 *    Created:      28-12-2026
 *    Modified:     28-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _JANUS_PICTURE_H_
#define _JANUS_PICTURE_H_

#include <stddef.h>
#include <stdint.h>

/* The VDP2's registers, TVMD (180000H) to COBB (18011EH): ST-058-R2 16.1, pp. 296-314. */
#define PICTURE_REGS_BYTES 0x120u

/* Where its memories are, on the console's bus (ST-058-R2 1.2, p. 3). */
#define PICTURE_VRAM 0x05E00000u
#define PICTURE_CRAM 0x05F00000u

/* size bytes of the console's memory at address, both even: 1, or 0 with the reason said by the reader. */
typedef int (*picture_read)(void *context, uint32_t address, uint8_t *data, uint32_t size);

/* The frame the registers in regs (as the bus holds them, high byte first) show: RGBA, *width by *height, malloc'd.
   1; 0 with why saying which mode isn't composed; -1 when a read failed. Only what the picture uses is read. */
int picture_compose(const uint8_t *regs, picture_read read, void *context, uint8_t **rgba, int *width, int *height,
	char *why, size_t why_size);

#endif
