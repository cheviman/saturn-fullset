/**
 *    Name:         main.c
 *    Description:  libtga's decode on the SH-2: make_images.py's images and one built here, decoded and what came out
 *                  printed over the master's SCI; tga_cmap.py checks it against the image files. The colour maps
 *                  (#769, #770), 15- and 16-bit colours (#775), an odd pixel count (#776), a tiled image past 1024
 *                  cells (#777).
 *    Version:      0.2.0
 *    Created:      14-12-2026
 *    Modified:     14-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The sdk before #775 stops on an address error at the first 16-bit word at an odd address: map16's and rle16's
 *    cases come last, so what it does with the rest shows.
 *
 *    Lines:
 *    - for each colour-mapped image and each colour read as transparent (entry 5's, entry 0's, one no entry has):
 *      "case <image> <transparent word> <entries> <linear return> <tiled return>", "pal <word>..." with one word an
 *      entry, "lin <byte>..." and "til <byte>..." with the whole of each buffer;
 *    - for each true colour image, entry 5's colour transparent: "true <image> <return>" and "pix <word>..." with the
 *      whole buffer;
 *    - "big <return> <hash>": the tiled image built here, h = h * 31 + c over the decoded bytes;
 *    - "error <text>": tga_error_stringify of TGA_MEMORY_UNALIGNMENT_ERROR.
 *    The buffers hold UNWRITTEN before the decode, so what isn't written shows.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <janus.h>

#include <tga.h>

/* make_images.py's images of 16x8 pixels (odd.tga's 3x3 fit too): change one, change the other. */
#define IMAGE_PIXELS		128
#define ENTRIES_MAX		17
#define UNWRITTEN		0xEE

/* The colours read as transparent, as libtga compares them: 5 bits a channel, blue in bits 14-10, green in 9-5, red
 * in 4-0 (VDP2 ST-058-R2, the RGB format of color RAM). */
#define COLOUR_ENTRY_5		0x7C1F	/* magenta */
#define COLOUR_ENTRY_0		0x03E0	/* entry 0's green */
#define COLOUR_NONE		0x0000	/* black: no entry is black */

/* The image built here, a screen's size: 40 x 28 = 1120 cells, past the 1024 a 16-bit offset reaches. Pixel (x, y)
 * has the index (x / 8 + y / 8) modulo BIG_ENTRIES. tga_cmap.py builds the same. */
#define BIG_WIDTH		320
#define BIG_HEIGHT		224
#define BIG_ENTRIES		16
#define TGA_HEADER_BYTES	18
#define BIG_CMAP_BYTES		(BIG_ENTRIES * 3)
#define HASH_MUL		31UL

extern const uint8_t colours16_tga[];
extern const uint8_t colours17_tga[];
extern const uint8_t map15_tga[];
extern const uint8_t map16_tga[];
extern const uint8_t odd_tga[];
extern const uint8_t true16_tga[];
extern const uint8_t rle16_tga[];

typedef struct {
	const char *name;
	const uint8_t *file;
} image_t;

static uint16_t _palette[ENTRIES_MAX];
static uint8_t _linear[IMAGE_PIXELS];
static uint8_t _tiled[IMAGE_PIXELS];
static uint16_t _pixels[IMAGE_PIXELS];

static uint8_t _big_file[TGA_HEADER_BYTES + BIG_CMAP_BYTES + (BIG_WIDTH * BIG_HEIGHT)];
static uint8_t _big_tiled[BIG_WIDTH * BIG_HEIGHT];

static void
_print_bytes(const char *label, const uint8_t *bytes, uint32_t count)
{
	printf("%s", label);
	for (uint32_t i = 0; i < count; i++) {
		printf(" %02X", (unsigned int)bytes[i]);
	}
	printf("\n");
}

static bool
_read(tga_t *tga, const char *name, const uint8_t *file, uint16_t transparent)
{
	*tga = (tga_t){
		.tga_options = {
			.transparent_pixel = transparent,
			.msb = false
		}
	};

	const int32_t read = tga_read(tga, file);

	if (read != TGA_FILE_OK) {
		printf("read %s %ld\n", name, (long)read);
	}

	return read == TGA_FILE_OK;
}

static void
_case_run(const image_t *image, uint16_t transparent)
{
	tga_t tga;

	if (!_read(&tga, image->name, image->file, transparent)) {
		return;
	}

	memset(_palette, 0, sizeof(_palette));
	memset(_linear, UNWRITTEN, sizeof(_linear));
	memset(_tiled, UNWRITTEN, sizeof(_tiled));

	const int32_t entries = tga_cmap_decode(&tga, _palette);
	const int32_t linear = tga_image_decode(&tga, _linear);
	const int32_t tiled = tga_image_decode_tiled(&tga, _tiled);

	printf("case %s %04X %ld %ld %ld\n", image->name, (unsigned int)transparent, (long)entries, (long)linear,
	    (long)tiled);

	printf("pal");
	for (int32_t i = 0; (i < entries) && (i < ENTRIES_MAX); i++) {
		printf(" %04X", (unsigned int)_palette[i]);
	}
	printf("\n");

	_print_bytes("lin", _linear, IMAGE_PIXELS);
	_print_bytes("til", _tiled, IMAGE_PIXELS);
}

static void
_true_run(const image_t *image)
{
	tga_t tga;

	if (!_read(&tga, image->name, image->file, COLOUR_ENTRY_5)) {
		return;
	}

	memset(_pixels, UNWRITTEN, sizeof(_pixels));

	const int32_t result = tga_image_decode(&tga, _pixels);

	printf("true %s %ld\n", image->name, (long)result);

	printf("pix");
	for (uint32_t i = 0; i < IMAGE_PIXELS; i++) {
		printf(" %04X", (unsigned int)_pixels[i]);
	}
	printf("\n");
}

static void
_cases_run(const image_t *image)
{
	static const uint16_t transparents[] = { COLOUR_ENTRY_5, COLOUR_ENTRY_0, COLOUR_NONE };

	for (uint32_t t = 0; t < (sizeof(transparents) / sizeof(transparents[0])); t++) {
		_case_run(image, transparents[t]);
	}
}

static void
_big_run(void)
{
	/* An uncompressed colour-mapped TGA of 24-bit entries, the origin at the top left */
	static const uint8_t header[TGA_HEADER_BYTES] = {
		0, 1, 1,
		0, 0, BIG_ENTRIES, 0, 24,
		0, 0, 0, 0,
		BIG_WIDTH & 0xFF, BIG_WIDTH >> 8, BIG_HEIGHT & 0xFF, BIG_HEIGHT >> 8,
		8, 0x20
	};

	memcpy(_big_file, header, sizeof(header));

	uint8_t * const pixels = &_big_file[TGA_HEADER_BYTES + BIG_CMAP_BYTES];

	for (uint32_t y = 0; y < BIG_HEIGHT; y++) {
		for (uint32_t x = 0; x < BIG_WIDTH; x++) {
			pixels[(y * BIG_WIDTH) + x] = ((x / 8) + (y / 8)) % BIG_ENTRIES;
		}
	}

	tga_t tga;

	/* The colour map is all black, and no colour of it is transparent: the indices stay. */
	if (!_read(&tga, "big", _big_file, COLOUR_ENTRY_5)) {
		return;
	}

	memset(_big_tiled, UNWRITTEN, sizeof(_big_tiled));

	const int32_t result = tga_image_decode_tiled(&tga, _big_tiled);

	uint32_t hash = 0;

	for (uint32_t i = 0; i < sizeof(_big_tiled); i++) {
		hash = (hash * HASH_MUL) + _big_tiled[i];
	}

	printf("big %ld %08lX\n", (long)result, (unsigned long)hash);
}

int
main(void)
{
	static const image_t images[] = {
		{ "colours16", colours16_tga },
		{ "colours17", colours17_tga },
		{ "map15", map15_tga },
		{ "odd", odd_tga }
	};
	static const image_t true16 = { "true16", true16_tga };
	/* 16-bit words at odd addresses */
	static const image_t map16 = { "map16", map16_tga };
	static const image_t rle16 = { "rle16", rle16_tga };

	for (uint32_t i = 0; i < (sizeof(images) / sizeof(images[0])); i++) {
		_cases_run(&images[i]);
	}

	_true_run(&true16);
	_big_run();

	printf("error %s\n", tga_error_stringify(TGA_MEMORY_UNALIGNMENT_ERROR));

	_cases_run(&map16);
	_true_run(&rle16);

	printf("done\n");

	while (true) {
	}

	return 0;
}
