/**
 *    Name:         logo.h
 *    Description:  A stand-in for the header satasset --disc writes for logo.png as pal8 (saturn_asset_file, #913), for
 *                  sdk/tests/doc_examples.py: the names and the types it gives, with a picture of 64x32 dots.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef DOC_EXAMPLES_LOGO_H
#define DOC_EXAMPLES_LOGO_H

#include <stdint.h>

#define LOGO_WIDTH 64
#define LOGO_HEIGHT 32
#define LOGO_BPP 8
#define LOGO_COLORS 256
#define LOGO_DATA_OFFSET 0
#define LOGO_DATA_SIZE 2048
#define LOGO_PALETTE_OFFSET 2048
#define LOGO_PALETTE_SIZE 512
#define LOGO_FILE_SIZE 2560

static inline const uint8_t *logo(const void *file) {
	return (const uint8_t *)((const uint8_t *)file + LOGO_DATA_OFFSET);
}

static inline const uint16_t *logo_palette(const void *file) {
	return (const uint16_t *)((const uint8_t *)file + LOGO_PALETTE_OFFSET);
}

#endif
