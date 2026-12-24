/**
 *    Name:         cinepak.c
 *    Description:  The decoder of Cinepak pictures (cinepak.h, #936)
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The format, from its public descriptions: a picture's header (flags, 24 bits of length, width, height, the strips'
 *    count, big-endian 16 bits each), then the strips (id, size, top, left, bottom, right), each with its chunks (id,
 *    size). The ids are read by their high byte, whose bits are the chunk's options (CHUNK_*).
 */

#include <stddef.h>
#include <string.h>

#include "cinepak.h"

/* The picture's header: its flags' bit 0, clear when each strip's codebooks start as the ones of the strip above it in
 * the same picture; and where its fields are. */
#define PICTURE_HEADER_SIZE	10
#define PICTURE_STRIPS_KEEP	0x01
#define PICTURE_WIDTH		4
#define PICTURE_HEIGHT		6
#define PICTURE_STRIPS		8

/* The Saturn's movies have 2 bytes more after the header, or 6 (FE 00 00 06 00 00) in some (FFmpeg's cinepak.c,
 * sega_film_skip_bytes). A strip's id is 10H or 11H, so the header's next byte says which it is. */
#define SATURN_SKIP		2
#define SATURN_SKIP_MARK	0xFE
#define SATURN_SKIP_MARKED	6

#define STRIP_HEADER_SIZE	12
#define STRIP_ID_KEY		0x10
#define STRIP_ID_INTER		0x11
#define STRIP_TOP		4
#define STRIP_BOTTOM		8

/* A chunk's id: 20H to 27H a codebook, 30H to 32H the blocks. */
#define CHUNK_HEADER_SIZE	4
#define CHUNK_CODEBOOK		0x20
#define CHUNK_BLOCKS		0x30
#define CHUNK_KIND		0xF0
/* A codebook's options: only the entries whose bit is set; V1's, not V4's; entries of 4 luminances with no colour. */
#define CODEBOOK_SOME		0x01
#define CODEBOOK_V1		0x02
#define CODEBOOK_GREY		0x04
/* The blocks' options: a bit says whether each one changes; all are V1's. */
#define BLOCKS_SOME		0x01
#define BLOCKS_V1		0x02

#define ENTRIES			256
#define ENTRY_PIXELS		4
#define BLOCK_SIDE		4
#define BLOCKS(length)		(((length) + (BLOCK_SIDE - 1)) / BLOCK_SIDE)
#define FLAGS_BYTES		4
#define FLAGS_FIRST		0x80000000U

/* The words of 32 bits of a block's line, and of the longest. */
#define BLOCK_WORDS(pixels)	(BLOCK_SIDE * (uint32_t)(pixels) / sizeof(uint32_t))
#define BLOCK_WORDS_MAX		4
/* The words of 32 bits of an entry of a codebook, and of a codebook. */
#define ENTRY_WORDS(pixels)	(ENTRY_PIXELS * (uint32_t)(pixels) / sizeof(uint32_t))
#define BOOK_WORDS(pixels)	(ENTRIES * ENTRY_WORDS(pixels))
#define STRIP_WORDS(pixels)	(2 * BOOK_WORDS(pixels))

_Static_assert(BLOCK_WORDS(CODEC_CINEPAK_RGB888) == BLOCK_WORDS_MAX, "a block's line in 24 bits");
_Static_assert(STRIP_WORDS(CODEC_CINEPAK_RGB555) * sizeof(uint32_t) == CODEC_CINEPAK_STRIP_BYTES,
    "a strip's codebooks in 15 bits");

/* RGB555 with its top bit, and the VDP2's RGB888's. */
#define RGB555_OPAQUE		0x8000U
#define RGB888_OPAQUE		0x80000000U

typedef bool (*strip_function_t)(uint32_t *books, const uint8_t *data, const uint8_t *end, uint32_t *to, uint32_t line,
    uint32_t width, uint32_t height);

static uint32_t
_u16(const uint8_t *data)
{
	return ((uint32_t)data[0] << 8) | data[1];
}

static uint32_t
_u32(const uint8_t *data)
{
	return (_u16(data) << 16) | _u16(&data[2]);
}

static inline uint32_t
_clip(int32_t value)
{
	/* In range almost always: one test for both ends. */
	if ((uint32_t)value > 255) {
		return (value < 0) ? 0 : 255;
	}
	return (uint32_t)value;
}

static inline uint32_t
_pixel(int32_t y, int32_t red, int32_t green, int32_t blue, codec_cinepak_pixels_t pixels)
{
	const uint32_t r = _clip(y + red);
	const uint32_t g = _clip(y - green);
	const uint32_t b = _clip(y + blue);

	if (pixels == CODEC_CINEPAK_RGB555) {
		return RGB555_OPAQUE | ((b >> 3) << 10) | ((g >> 3) << 5) | (r >> 3);
	}
	return RGB888_OPAQUE | (b << 16) | (g << 8) | r;
}

/* An entry's bytes as the pixels it draws, two of them a word in 15 bits. */
static inline void
_entry(uint32_t *entry, const uint8_t *data, bool grey, codec_cinepak_pixels_t pixels)
{
	const int32_t u = grey ? 0 : (int8_t)data[4];
	const int32_t v = grey ? 0 : (int8_t)data[5];
	const int32_t red = 2 * v;
	const int32_t green = ((u + 1) >> 1) + v;
	const int32_t blue = 2 * u;

	if (pixels == CODEC_CINEPAK_RGB555) {
		entry[0] = (_pixel(data[0], red, green, blue, pixels) << 16) | _pixel(data[1], red, green, blue, pixels);
		entry[1] = (_pixel(data[2], red, green, blue, pixels) << 16) | _pixel(data[3], red, green, blue, pixels);
		return;
	}
	for (uint32_t i = 0; i < ENTRY_PIXELS; i++) {
		entry[i] = _pixel(data[i], red, green, blue, pixels);
	}
}

/* A codebook's chunk: every entry from the first on while there is data, or the ones whose bit is set, 32 to a word.
 * One cut short leaves the others as they were, as FFmpeg's does: encoders send as many as they have. */
static void
_codebook(uint32_t *book, uint32_t id, const uint8_t *data, const uint8_t *end, codec_cinepak_pixels_t pixels)
{
	const bool grey = (id & CODEBOOK_GREY) != 0;
	const uint32_t size = grey ? 4 : 6;
	uint32_t flags = 0;
	uint32_t mask = 0;

	for (uint32_t i = 0; i < ENTRIES; i++) {
		if ((id & CODEBOOK_SOME) != 0) {
			mask >>= 1;
			if (mask == 0) {
				if ((end - data) < FLAGS_BYTES) {
					return;
				}
				flags = _u32(data);
				data += FLAGS_BYTES;
				mask = FLAGS_FIRST;
			}
			if ((flags & mask) == 0) {
				continue;
			}
		}
		if ((uint32_t)(end - data) < size) {
			return;
		}
		_entry(&book[i * ENTRY_WORDS(pixels)], data, grey, pixels);
		data += size;
	}
}

/* A V1 block: each pixel of the entry as 2x2. */
static inline void
_block_v1(uint32_t *to, uint32_t line, const uint32_t *entry, codec_cinepak_pixels_t pixels)
{
	if (pixels == CODEC_CINEPAK_RGB555) {
		const uint32_t top = entry[0];
		const uint32_t bottom = entry[1];
		uint32_t left = (top & 0xFFFF0000U) | (top >> 16);
		uint32_t right = (top << 16) | (top & 0x0000FFFFU);

		to[0] = left;
		to[1] = right;
		to += line;
		to[0] = left;
		to[1] = right;
		to += line;
		left = (bottom & 0xFFFF0000U) | (bottom >> 16);
		right = (bottom << 16) | (bottom & 0x0000FFFFU);
		to[0] = left;
		to[1] = right;
		to += line;
		to[0] = left;
		to[1] = right;
		return;
	}
	for (uint32_t y = 0; y < BLOCK_SIDE; y++) {
		const uint32_t * const row = &entry[y & 2];

		to[0] = row[0];
		to[1] = row[0];
		to[2] = row[1];
		to[3] = row[1];
		to += line;
	}
}

/* A V4 block: an entry for each quarter. */
static inline void
_block_v4(uint32_t *to, uint32_t line, const uint32_t *book, const uint8_t *data, codec_cinepak_pixels_t pixels)
{
	const uint32_t words = ENTRY_WORDS(pixels);

	for (uint32_t half = 0; half < 2; half++) {
		const uint32_t * const left = &book[data[0] * words];
		const uint32_t * const right = &book[data[1] * words];

		data += 2;
		if (pixels == CODEC_CINEPAK_RGB555) {
			to[0] = left[0];
			to[1] = right[0];
			to += line;
			to[0] = left[1];
			to[1] = right[1];
			to += line;
		} else {
			for (uint32_t y = 0; y < ENTRY_PIXELS; y += 2) {
				to[0] = left[y];
				to[1] = left[y + 1];
				to[2] = right[y];
				to[3] = right[y + 1];
				to += line;
			}
		}
	}
}

/* The part of a block that is inside the picture, where its right or its lower side isn't: nothing is written past the
 * picture's size (#936). */
static void
_block_edge_copy(uint32_t *to, uint32_t line, const uint32_t *block, uint32_t width, uint32_t height,
    codec_cinepak_pixels_t pixels)
{
	const uint32_t halves = width * (uint32_t)pixels / sizeof(uint16_t);

	for (uint32_t y = 0; y < height; y++) {
		uint16_t * const out = (uint16_t *)(void *)&to[y * line];
		const uint16_t * const in = (const uint16_t *)(const void *)&block[y * BLOCK_WORDS(pixels)];

		for (uint32_t i = 0; i < halves; i++) {
			out[i] = in[i];
		}
	}
}

/* The blocks' chunk of a strip, from its first line. False when the data ends before the blocks. line is the words from
 * a line to the next, and width and height the pixels of the picture from there on. edges is false for a picture of
 * whole blocks, a loop of its own: with the test in it, a 320x224 movie took 31% longer to decode. */
static inline __attribute__((always_inline)) bool
_blocks(const uint32_t *v4, const uint32_t *v1, uint32_t id, const uint8_t *data, const uint8_t *end, uint32_t *to,
    uint32_t line, uint32_t width, uint32_t height, codec_cinepak_pixels_t pixels, bool edges)
{
	const uint32_t columns = BLOCKS(width);
	const uint32_t rows = BLOCKS(height);
	const uint32_t whole_columns = width / BLOCK_SIDE;
	const uint32_t whole_rows = height / BLOCK_SIDE;
	uint32_t flags = 0;
	uint32_t mask = 0;

	for (uint32_t row = 0; row < rows; row++) {
		uint32_t *next = to;

		for (uint32_t column = 0; column < columns; column++) {
			uint32_t * const place = next;

			next += BLOCK_WORDS(pixels);
			if ((id & BLOCKS_SOME) != 0) {
				mask >>= 1;
				if (mask == 0) {
					if ((end - data) < FLAGS_BYTES) {
						return false;
					}
					flags = _u32(data);
					data += FLAGS_BYTES;
					mask = FLAGS_FIRST;
				}
				if ((flags & mask) == 0) {
					continue;
				}
			}

			const bool edge = edges && ((column >= whole_columns) || (row >= whole_rows));
			uint32_t scratch[BLOCK_SIDE * BLOCK_WORDS_MAX];
			uint32_t * const block = edge ? scratch : place;
			const uint32_t block_line = edge ? BLOCK_WORDS(pixels) : line;
			bool quarters = false;

			if ((id & BLOCKS_V1) == 0) {
				mask >>= 1;
				if (mask == 0) {
					if ((end - data) < FLAGS_BYTES) {
						return false;
					}
					flags = _u32(data);
					data += FLAGS_BYTES;
					mask = FLAGS_FIRST;
				}
				quarters = (flags & mask) != 0;
			}
			if (quarters) {
				if ((end - data) < ENTRY_PIXELS) {
					return false;
				}
				_block_v4(block, block_line, v4, data, pixels);
				data += ENTRY_PIXELS;
			} else {
				if (data == end) {
					return false;
				}
				_block_v1(block, block_line, &v1[*data * ENTRY_WORDS(pixels)], pixels);
				data++;
			}
			if (edge) {
				_block_edge_copy(place, line, scratch,
				    (column >= whole_columns) ? width % BLOCK_SIDE : BLOCK_SIDE,
				    (row >= whole_rows) ? height % BLOCK_SIDE : BLOCK_SIDE, pixels);
			}
		}
		to += BLOCK_SIDE * line;
	}
	return true;
}

/* A strip's chunks, the pixels' kind known when it is compiled: a loop for each. */
static inline __attribute__((always_inline)) bool
_strip(uint32_t *books, const uint8_t *data, const uint8_t *end, uint32_t *to, uint32_t line, uint32_t width,
    uint32_t height, codec_cinepak_pixels_t pixels, bool edges)
{
	uint32_t * const v4 = books;
	uint32_t * const v1 = &books[BOOK_WORDS(pixels)];

	while ((end - data) >= CHUNK_HEADER_SIZE) {
		const uint32_t id = data[0];
		const uint32_t size = _u16(&data[2]);

		if (size < CHUNK_HEADER_SIZE || size > (uint32_t)(end - data)) {
			return false;
		}

		const uint8_t * const chunk_end = data + size;

		data += CHUNK_HEADER_SIZE;
		if ((id & CHUNK_KIND) == CHUNK_CODEBOOK) {
			_codebook(((id & CODEBOOK_V1) != 0) ? v1 : v4, id, data, chunk_end, pixels);
		} else if ((id & CHUNK_KIND) == CHUNK_BLOCKS) {
			/* The last one of a strip. */
			return _blocks(v4, v1, id, data, chunk_end, to, line, width, height, pixels, edges);
		}
		data = chunk_end;
	}
	/* No blocks: the strip stays as it was. */
	return true;
}

/* The four kinds of strip, each its own function: only what a movie uses stays in the cache. */
static __attribute__((noinline)) bool
_strip_555(uint32_t *books, const uint8_t *data, const uint8_t *end, uint32_t *to, uint32_t line, uint32_t width,
    uint32_t height)
{
	return _strip(books, data, end, to, line, width, height, CODEC_CINEPAK_RGB555, false);
}

static __attribute__((noinline)) bool
_strip_555_edges(uint32_t *books, const uint8_t *data, const uint8_t *end, uint32_t *to, uint32_t line, uint32_t width,
    uint32_t height)
{
	return _strip(books, data, end, to, line, width, height, CODEC_CINEPAK_RGB555, true);
}

static __attribute__((noinline)) bool
_strip_888(uint32_t *books, const uint8_t *data, const uint8_t *end, uint32_t *to, uint32_t line, uint32_t width,
    uint32_t height)
{
	return _strip(books, data, end, to, line, width, height, CODEC_CINEPAK_RGB888, false);
}

static __attribute__((noinline)) bool
_strip_888_edges(uint32_t *books, const uint8_t *data, const uint8_t *end, uint32_t *to, uint32_t line, uint32_t width,
    uint32_t height)
{
	return _strip(books, data, end, to, line, width, height, CODEC_CINEPAK_RGB888, true);
}

void
codec_cinepak_init(codec_cinepak_t *decoder, void *codebooks, uint8_t strips, codec_cinepak_pixels_t pixels)
{
	decoder->codebooks = codebooks;
	decoder->strips = strips;
	decoder->pixels = (uint8_t)pixels;
	/* The first picture sends its codebooks; one that doesn't draws entries of 0, not of what was there. */
	(void)memset(codebooks, 0, CODEC_CINEPAK_MEMORY_SIZE(strips, pixels));
}

bool
codec_cinepak_decode(codec_cinepak_t *decoder, const uint8_t *data, uint32_t size, void *to, uint32_t line_bytes,
    uint32_t width_max, uint32_t height_max)
{
	const uint8_t * const end = data + size;

	if (size < PICTURE_HEADER_SIZE + STRIP_HEADER_SIZE) {
		return false;
	}

	const bool keep = (data[0] & PICTURE_STRIPS_KEEP) != 0;
	const uint32_t picture_width = _u16(&data[PICTURE_WIDTH]);
	const uint32_t picture_height = _u16(&data[PICTURE_HEIGHT]);
	const uint32_t width = (picture_width < width_max) ? picture_width : width_max;
	const uint32_t height = (picture_height < height_max) ? picture_height : height_max;
	const uint32_t strips = _u16(&data[PICTURE_STRIPS]);
	const uint32_t words = STRIP_WORDS(decoder->pixels);
	const bool edges = (width % BLOCK_SIDE) != 0 || (height % BLOCK_SIDE) != 0;
	const strip_function_t strip = (decoder->pixels == CODEC_CINEPAK_RGB555) ?
	    (edges ? _strip_555_edges : _strip_555) : (edges ? _strip_888_edges : _strip_888);
	uint32_t top = 0;

	if (strips == 0 || strips > decoder->strips) {
		return false;
	}
	/* The picture's size is the data's word, the output's the program's (#936). One rounded up to whole blocks, as an
	 * encoder may say it, is drawn without what passes the output; a larger one isn't this movie's. */
	if (BLOCKS(picture_width) > BLOCKS(width_max) || BLOCKS(picture_height) > BLOCKS(height_max) ||
	    width > line_bytes / decoder->pixels) {
		return false;
	}
	data += PICTURE_HEADER_SIZE;
	if (data[0] == SATURN_SKIP_MARK) {
		data += SATURN_SKIP_MARKED;
	} else if (data[0] != STRIP_ID_KEY && data[0] != STRIP_ID_INTER) {
		data += SATURN_SKIP;
	}

	for (uint32_t i = 0; i < strips; i++) {
		if ((end - data) < STRIP_HEADER_SIZE || (data[0] != STRIP_ID_KEY && data[0] != STRIP_ID_INTER)) {
			return false;
		}

		const uint32_t strip_size = _u16(&data[2]);

		if (strip_size < STRIP_HEADER_SIZE || strip_size > (uint32_t)(end - data)) {
			return false;
		}

		/* A top of 0 below the first strip is where the one above ended, and its bottom is then its height. */
		uint32_t first = _u16(&data[STRIP_TOP]);
		uint32_t last = _u16(&data[STRIP_BOTTOM]);

		if (first == 0) {
			first = top;
			last += top;
		}
		if ((first % BLOCK_SIDE) != 0 || last <= first || first >= height) {
			return false;
		}
		top = last;
		last = (last + (BLOCK_SIDE - 1)) & ~(uint32_t)(BLOCK_SIDE - 1);
		if (last > height) {
			last = height;
		}

		uint32_t * const books = &decoder->codebooks[i * words];

		if (i != 0 && !keep) {
			(void)memcpy(books, books - words, words * sizeof(uint32_t));
		}

		const uint8_t * const chunks = data + STRIP_HEADER_SIZE;
		uint32_t * const from = (uint32_t *)(void *)((uint8_t *)to + first * line_bytes);
		const uint32_t line = line_bytes / sizeof(uint32_t);
		const uint32_t lines = last - first;

		data += strip_size;
		if (!strip(books, chunks, data, from, line, width, lines)) {
			return false;
		}
	}
	return true;
}
