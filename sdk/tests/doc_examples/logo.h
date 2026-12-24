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

// Declared alone: the example is compiled as a function's body, which can't hold a static function. The real ones are
// static inline, and give the array's place in the file.
const uint8_t *logo(const void *file);
const uint16_t *logo_palette(const void *file);

#endif
