/**
 *    Name:         main.c
 *    Description:  size_report.py's program (#692): a picture it copies to VRAM, and with SIZE_REPORT_ARRAY one array
 *                  of a known size more. Nothing runs it: the test reads what the build says of it.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include "sheet.h"

// size_report.py's ARRAY_BYTES. A multiple of every alignment .bss has, so what is after it moves and no gap changes.
#define KNOWN_ARRAY_BYTES 4096

#ifdef SIZE_REPORT_ARRAY
uint8_t known_array[KNOWN_ARRAY_BYTES];
#endif

int
main(void)
{
	volatile uint8_t *const vram = (volatile uint8_t *)VDP1_VRAM(0);
	volatile uint16_t *const cram = (volatile uint16_t *)VDP2_CRAM(0);

	// Not memcpy(): GCC puts a uint8_t array it copies whole among its constants, with no symbol (tools/sym/size.c).
	for (uint32_t i = 0; i < sizeof(sheet); i++)
		vram[i] = sheet[i];
	for (uint32_t i = 0; i < SHEET_COLORS; i++)
		cram[i] = sheet_palette[i];
	return 0;
}

void
user_init(void)
{
}
