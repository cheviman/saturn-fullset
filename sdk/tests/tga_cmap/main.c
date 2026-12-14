/**
 *    Name:         main.c
 *    Description:  libtga's colour-mapped decode on the SH-2 (#769, #770): make_images.py's two images, each decoded
 *                  with tga_cmap_decode, tga_image_decode and tga_image_decode_tiled for each colour read as
 *                  transparent, and what came out printed over the master's SCI; tga_cmap.py checks every pixel
 *                  against the image file.
 *    Version:      0.1.0
 *    Created:      14-12-2026
 *    Modified:     14-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The cases, in this order: for each image (colours16, colours17), the colour of entry 5 (magenta), the colour of
 *    entry 0 and a colour no entry has read as transparent. Lines, a case:
 *    "case <image> <transparent word> <entries> <linear return> <tiled return>", "pal <word>..." with one word an
 *    entry, "lin <byte>..." and "til <byte>..." with the whole of each buffer. The buffers hold UNWRITTEN before the
 *    decode, so a byte it doesn't write shows.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <janus.h>

#include <tga.h>

/* make_images.py's image: change one, change the other. */
#define IMAGE_WIDTH		16
#define IMAGE_HEIGHT		8
#define IMAGE_PIXELS		(IMAGE_WIDTH * IMAGE_HEIGHT)
#define ENTRIES_MAX		17
#define UNWRITTEN		0xEE

/* The colours read as transparent, as libtga compares them: 5 bits a channel, blue in bits 14-10, green in 9-5, red
 * in 4-0 (VDP2 ST-058-R2, the RGB format of color RAM). */
#define COLOUR_ENTRY_5		0x7C1F	/* magenta */
#define COLOUR_ENTRY_0		0x03E0	/* entry 0's green */
#define COLOUR_NONE		0x0000	/* black: no entry is black */

extern const uint8_t colours16_tga[];
extern const uint8_t colours17_tga[];

static uint16_t _palette[ENTRIES_MAX];
static uint8_t _linear[IMAGE_PIXELS];
static uint8_t _tiled[IMAGE_PIXELS];

static void
_print_bytes(const char *label, const uint8_t *bytes, uint32_t count)
{
	printf("%s", label);
	for (uint32_t i = 0; i < count; i++) {
		printf(" %02X", (unsigned int)bytes[i]);
	}
	printf("\n");
}

static void
_case_run(const char *name, const uint8_t *file, uint16_t transparent)
{
	tga_t tga = {
		.tga_options = {
			.transparent_pixel = transparent,
			.msb = false
		}
	};

	const int32_t read = tga_read(&tga, file);

	if (read != TGA_FILE_OK) {
		printf("read %s %ld\n", name, (long)read);
		return;
	}

	memset(_palette, 0, sizeof(_palette));
	memset(_linear, UNWRITTEN, sizeof(_linear));
	memset(_tiled, UNWRITTEN, sizeof(_tiled));

	const int32_t entries = tga_cmap_decode(&tga, _palette);
	const int32_t linear = tga_image_decode(&tga, _linear);
	const int32_t tiled = tga_image_decode_tiled(&tga, _tiled);

	printf("case %s %04X %ld %ld %ld\n", name, (unsigned int)transparent, (long)entries, (long)linear,
	    (long)tiled);

	printf("pal");
	for (int32_t i = 0; (i < entries) && (i < ENTRIES_MAX); i++) {
		printf(" %04X", (unsigned int)_palette[i]);
	}
	printf("\n");

	_print_bytes("lin", _linear, IMAGE_PIXELS);
	_print_bytes("til", _tiled, IMAGE_PIXELS);
}

int
main(void)
{
	static const struct {
		const char *name;
		const uint8_t *file;
	} images[] = {
		{ "colours16", colours16_tga },
		{ "colours17", colours17_tga }
	};
	static const uint16_t transparents[] = { COLOUR_ENTRY_5, COLOUR_ENTRY_0, COLOUR_NONE };

	for (uint32_t i = 0; i < (sizeof(images) / sizeof(images[0])); i++) {
		for (uint32_t t = 0; t < (sizeof(transparents) / sizeof(transparents[0])); t++) {
			_case_run(images[i].name, images[i].file, transparents[t]);
		}
	}

	printf("done\n");

	while (true) {
	}

	return 0;
}
