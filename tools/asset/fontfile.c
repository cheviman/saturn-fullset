/**
 *    Name:         fontfile.c
 *    Description:  A font file as satasset's font format takes it (#695): a BDF bitmap font read as it is (Adobe's
 *                  Glyph Bitmap Distribution Format 2.2), or a TrueType/OpenType outline font rasterized by
 *                  stb_truetype (tools/third_party/stb, public domain), each glyph of the characters file placed
 *                  in one cell on a shared baseline.
 *    Version:      0.1.0
 *    Created:      12-12-2026
 *    Modified:     12-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Placing a glyph: every glyph is drawn with its top-left dot at the pen (text.h), so the cell holds the glyph
 *    as the pen would put it. Column origin_x of the cell is the pen; a glyph's dots start at origin_x plus its
 *    left bearing. Row baseline is the first row under the baseline; a glyph's dots start that many rows above it
 *    as its ascent says. origin_x is the most any glyph reaches left of the pen (0 when none does), so a font
 *    whose 'j' hangs left of the pen keeps it whole, and the whole string is drawn origin_x dots right of the x it
 *    is given (<SYMBOL>_ORIGIN_X says how many). baseline is the font's own ascent (BDF: FONT_ASCENT; outline:
 *    hhea's ascender at the size, rounded up), or higher if a glyph of the font reaches above it; the cell's
 *    height is baseline plus the font's own descent, or more if a glyph reaches below it. So lines a cell apart
 *    are as far apart as the font's ascent and descent say.
 */

#include "fontfile.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// stb_truetype's code is compiled in stb_truetype.c, with stb_image's warnings policy (tools/CMakeLists.txt).
#include "stb_truetype.h"

// The size of a line of a BDF file this reader takes: BDF 2.2 caps a line at 65535 characters, a bitmap row of
// a glyph the cells can hold is 62 hex digits.
#define BDF_LINE_MAX 4096
// A BDF bitmap row: two hex digits a byte, eight dots a byte, the left dot in the high bit (BDF 2.2, BITMAP).
#define BDF_DOTS_PER_BYTE 8
#define BDF_HEX_PER_BYTE 2
#define BDF_HIGH_BIT 0x80
// BDF 2.2, ENCODING: -1 is a glyph with no standard encoding.
#define BDF_UNENCODED (-1)
// The first size of the glyph list: it doubles from there.
#define BDF_GLYPHS_FIRST 64
// stb_truetype: the font in a collection's first place, and a font with no glyph for a character gives glyph 0
// (.notdef, OpenType 'cmap').
#define OUTLINE_FONT_INDEX 0
#define OUTLINE_NO_GLYPH 0
// OpenType 'head': unitsPerEm is the uint16 at offset 18.
#define HEAD_UNITS_PER_EM 18
// A dot's grey in the palette, as Janus's RGB1555: bit 15 set (opaque), then 5 bits each of blue, green and red.
#define RGB1555_OPAQUE 0x8000
#define RGB1555_BLUE_SHIFT 10
#define RGB1555_GREEN_SHIFT 5
#define RGB_TO_5BIT 3
// The longest UTF-8 sequence and its NUL, for a character named in a message.
#define UTF8_NAME_MAX 5

// A glyph's dots as the file gives them, before they are placed: w x h coverages from 0 to
// FONTFILE_COVERAGE_FULL, its top-left dot x0 dots right of the pen and y0 rows under the baseline (negative:
// above), and its advance.
typedef struct {
	int x0;
	int y0;
	int w;
	int h;
	uint8_t *coverage;
	int advance;
} Ink;

// One glyph of a BDF file.
typedef struct {
	long encoding;
	int dwidth;
	int bbx_w;
	int bbx_h;
	int bbx_x;
	int bbx_y;
	uint8_t *bits;   // bbx_h rows of bbx_w dots, one byte a dot, 0 or 1
	int line;        // STARTCHAR's line, for a message
} BdfGlyph;

typedef struct {
	BdfGlyph *glyphs;
	int count;
	int ascent;
	int descent;
} Bdf;

static void *
fontfile_alloc(size_t count, size_t size)
{
	void *p = calloc(count ? count : 1, size ? size : 1);
	if (!p) {
		fprintf(stderr, "satasset: out of memory\n");
		exit(1);
	}
	return p;
}

static const char *
extension_of(const char *path)
{
	const char *dot = strrchr(path, '.');
	const char *slash = strrchr(path, '/');
	const char *back = strrchr(path, '\\');
	if (!dot || (slash && slash > dot) || (back && back > dot)) {
		return "";
	}
	return dot + 1;
}

static int
extension_is(const char *path, const char *ext)
{
	const char *e = extension_of(path);
	size_t n = strlen(ext);
	if (strlen(e) != n) {
		return 0;
	}
	for (size_t i = 0; i < n; i++) {
		if (tolower((unsigned char)e[i]) != ext[i]) {
			return 0;
		}
	}
	return 1;
}

int
fontfile_is_bdf(const char *path)
{
	return extension_is(path, "bdf");
}

int
fontfile_is_outline(const char *path)
{
	return extension_is(path, "ttf") || extension_is(path, "otf");
}

// The character as UTF-8, for a message (The Unicode Standard, 3.9, Table 3-6).
static void
utf8_name(uint32_t point, char out[UTF8_NAME_MAX])
{
	if (point < 0x80) {
		out[0] = (char)point;
		out[1] = '\0';
	} else if (point < 0x800) {
		out[0] = (char)(0xC0 | (point >> 6));
		out[1] = (char)(0x80 | (point & 0x3F));
		out[2] = '\0';
	} else if (point < 0x10000) {
		out[0] = (char)(0xE0 | (point >> 12));
		out[1] = (char)(0x80 | ((point >> 6) & 0x3F));
		out[2] = (char)(0x80 | (point & 0x3F));
		out[3] = '\0';
	} else {
		out[0] = (char)(0xF0 | (point >> 18));
		out[1] = (char)(0x80 | ((point >> 12) & 0x3F));
		out[2] = (char)(0x80 | ((point >> 6) & 0x3F));
		out[3] = (char)(0x80 | (point & 0x3F));
		out[4] = '\0';
	}
}

// "satasset: <path>: U+XXXX 'c' (<chars>:<line>:<column>) <why>": the glyph a refusal is about.
static void
error_glyph(const char *path, const char *chars_path, const Chars *chars, int i, const char *why)
{
	char name[UTF8_NAME_MAX];
	utf8_name(chars->points[i], name);
	fprintf(stderr, "satasset: %s: U+%04X '%s' (%s:%d:%d) %s\n", path, (unsigned)chars->points[i], name, chars_path,
		chars->lines[i], chars->columns[i], why);
}

static uint8_t *
file_read(const char *path, size_t *size)
{
	FILE *f = fopen(path, "rb");
	if (!f) {
		return NULL;
	}
	if (fseek(f, 0, SEEK_END) != 0) {
		fclose(f);
		return NULL;
	}
	long n = ftell(f);
	if (n < 0 || fseek(f, 0, SEEK_SET) != 0) {
		fclose(f);
		return NULL;
	}
	uint8_t *data = (uint8_t *)fontfile_alloc((size_t)n + 1, 1);
	if (fread(data, 1, (size_t)n, f) != (size_t)n) {
		fclose(f);
		free(data);
		return NULL;
	}
	fclose(f);
	*size = (size_t)n;
	return data;
}

// ---- BDF ----

static int
hex_value(int c)
{
	if (c >= '0' && c <= '9') {
		return c - '0';
	}
	c = tolower(c);
	if (c >= 'a' && c <= 'f') {
		return c - 'a' + 10;
	}
	return -1;
}

static int
starts_keyword(const char *line, const char *keyword)
{
	size_t n = strlen(keyword);
	return strncmp(line, keyword, n) == 0 && (line[n] == '\0' || line[n] == ' ' || line[n] == '\t');
}

static void
bdf_free(Bdf *bdf)
{
	for (int i = 0; i < bdf->count; i++) {
		free(bdf->glyphs[i].bits);
	}
	free(bdf->glyphs);
	memset(bdf, 0, sizeof(*bdf));
}

static int
bdf_compare(const void *a, const void *b)
{
	long ea = ((const BdfGlyph *)a)->encoding;
	long eb = ((const BdfGlyph *)b)->encoding;
	return (ea > eb) - (ea < eb);
}

// Reads the BDF file: its glyphs with their encodings, DWIDTH, BBX and bitmap, and the font's FONT_ASCENT and
// FONT_DESCENT (from FONTBOUNDINGBOX when the properties don't give them). 0, or 1 with the reason printed.
static int
bdf_read(const char *path, Bdf *bdf)
{
	memset(bdf, 0, sizeof(*bdf));
	FILE *f = fopen(path, "rb");
	if (!f) {
		fprintf(stderr, "satasset: %s: cannot read\n", path);
		return 1;
	}
	char line[BDF_LINE_MAX];
	int number = 0;
	int capacity = 0;
	int have_ascent = 0;
	int have_descent = 0;
	int font_dwidth = -1;
	int fbb_h = 0;
	int fbb_y = 0;
	int have_fbb = 0;
	BdfGlyph *g = NULL;
	int bitmap_rows = -1;      // rows of the current glyph's bitmap still to read, -1 outside a BITMAP
	int started = 0;
	while (fgets(line, sizeof(line), f)) {
		number++;
		size_t len = strlen(line);
		// A line the buffer cut would be read on as the next one, and a bitmap would come apart silently.
		if (len == sizeof(line) - 1 && line[len - 1] != '\n' && !feof(f)) {
			fprintf(stderr, "satasset: %s:%d: a line longer than the %d characters this reader takes\n", path,
				number, BDF_LINE_MAX - 1);
			goto fail;
		}
		while (len && (line[len - 1] == '\n' || line[len - 1] == '\r')) {
			line[--len] = '\0';
		}
		if (bitmap_rows > 0) {
			int row = g->bbx_h - bitmap_rows;
			int bytes = (g->bbx_w + BDF_DOTS_PER_BYTE - 1) / BDF_DOTS_PER_BYTE;
			if ((int)len < bytes * BDF_HEX_PER_BYTE) {
				fprintf(stderr, "satasset: %s:%d: a bitmap row of %d dots needs %d hex digits\n", path, number,
					g->bbx_w, bytes * BDF_HEX_PER_BYTE);
				goto fail;
			}
			for (int x = 0; x < g->bbx_w; x++) {
				int hi = hex_value((unsigned char)line[(x / BDF_DOTS_PER_BYTE) * BDF_HEX_PER_BYTE]);
				int lo = hex_value((unsigned char)line[(x / BDF_DOTS_PER_BYTE) * BDF_HEX_PER_BYTE + 1]);
				if (hi < 0 || lo < 0) {
					fprintf(stderr, "satasset: %s:%d: '%s' is not a bitmap row in hex\n", path, number, line);
					goto fail;
				}
				int byte = (hi << 4) | lo;
				g->bits[row * g->bbx_w + x] = (byte & (BDF_HIGH_BIT >> (x % BDF_DOTS_PER_BYTE))) ? 1 : 0;
			}
			bitmap_rows--;
			continue;
		}
		if (starts_keyword(line, "STARTFONT")) {
			started = 1;
		} else if (starts_keyword(line, "FONT_ASCENT")) {
			have_ascent = sscanf(line + strlen("FONT_ASCENT"), "%d", &bdf->ascent) == 1;
		} else if (starts_keyword(line, "FONT_DESCENT")) {
			have_descent = sscanf(line + strlen("FONT_DESCENT"), "%d", &bdf->descent) == 1;
		} else if (starts_keyword(line, "FONTBOUNDINGBOX")) {
			int w;
			int x;
			have_fbb = sscanf(line + strlen("FONTBOUNDINGBOX"), "%d %d %d %d", &w, &fbb_h, &x, &fbb_y) == 4;
		} else if (starts_keyword(line, "STARTCHAR")) {
			if (bdf->count == capacity) {
				capacity = capacity ? capacity * 2 : BDF_GLYPHS_FIRST;
				bdf->glyphs = (BdfGlyph *)realloc(bdf->glyphs, (size_t)capacity * sizeof(BdfGlyph));
				if (!bdf->glyphs) {
					fprintf(stderr, "satasset: out of memory\n");
					exit(1);
				}
			}
			g = &bdf->glyphs[bdf->count++];
			memset(g, 0, sizeof(*g));
			g->encoding = BDF_UNENCODED;
			g->dwidth = font_dwidth;
			g->bbx_w = -1;
			g->line = number;
		} else if (g && starts_keyword(line, "ENCODING")) {
			// "ENCODING -1 <n>" names a glyph in another encoding: it has no Unicode one, so it stays unencoded.
			if (sscanf(line + strlen("ENCODING"), "%ld", &g->encoding) != 1) {
				fprintf(stderr, "satasset: %s:%d: ENCODING needs a number\n", path, number);
				goto fail;
			}
		} else if (starts_keyword(line, "DWIDTH")) {
			int dw;
			if (sscanf(line + strlen("DWIDTH"), "%d", &dw) != 1) {
				fprintf(stderr, "satasset: %s:%d: DWIDTH needs a number\n", path, number);
				goto fail;
			}
			// A DWIDTH before the first STARTCHAR is every glyph's (BDF 2.2, global metrics).
			if (g) {
				g->dwidth = dw;
			} else {
				font_dwidth = dw;
			}
		} else if (g && starts_keyword(line, "BBX")) {
			if (sscanf(line + strlen("BBX"), "%d %d %d %d", &g->bbx_w, &g->bbx_h, &g->bbx_x, &g->bbx_y) != 4 ||
			    g->bbx_w < 0 || g->bbx_h < 0) {
				fprintf(stderr, "satasset: %s:%d: BBX needs a width, a height and two offsets\n", path, number);
				goto fail;
			}
		} else if (g && starts_keyword(line, "BITMAP")) {
			if (g->bbx_w < 0) {
				fprintf(stderr, "satasset: %s:%d: BITMAP before the glyph's BBX\n", path, number);
				goto fail;
			}
			g->bits = (uint8_t *)fontfile_alloc((size_t)g->bbx_w * (size_t)g->bbx_h, 1);
			bitmap_rows = g->bbx_h;
		} else if (g && starts_keyword(line, "ENDCHAR")) {
			if (bitmap_rows != 0 && g->bbx_h != 0) {
				fprintf(stderr, "satasset: %s:%d: the glyph of line %d has no whole BITMAP\n", path, number,
					g->line);
				goto fail;
			}
			if (!g->bits) {
				g->bits = (uint8_t *)fontfile_alloc(1, 1);
			}
			g = NULL;
			bitmap_rows = -1;
		}
	}
	fclose(f);
	f = NULL;
	if (!started) {
		fprintf(stderr, "satasset: %s: not a BDF file (no STARTFONT)\n", path);
		goto fail;
	}
	// FONT_ASCENT and FONT_DESCENT are properties a BDF file may leave out; FONTBOUNDINGBOX is not.
	if (!have_ascent || !have_descent) {
		if (!have_fbb) {
			fprintf(stderr, "satasset: %s: no FONT_ASCENT, FONT_DESCENT or FONTBOUNDINGBOX\n", path);
			goto fail;
		}
		if (!have_ascent) {
			bdf->ascent = fbb_h + fbb_y;
		}
		if (!have_descent) {
			bdf->descent = -fbb_y;
		}
	}
	qsort(bdf->glyphs, (size_t)bdf->count, sizeof(BdfGlyph), bdf_compare);
	return 0;

fail:
	if (f) {
		fclose(f);
	}
	bdf_free(bdf);
	return 1;
}

static const BdfGlyph *
bdf_find(const Bdf *bdf, uint32_t point)
{
	BdfGlyph key;
	key.encoding = (long)point;
	return (const BdfGlyph *)bsearch(&key, bdf->glyphs, (size_t)bdf->count, sizeof(BdfGlyph), bdf_compare);
}

// The BDF glyph's dots as they are, trimmed to the rows and columns that have one: the cell is sized by dots, not
// by a bounding box that may hold empty rows.
static void
bdf_ink(const BdfGlyph *g, Ink *ink)
{
	int left = g->bbx_w;
	int right = -1;
	int top = g->bbx_h;
	int bottom = -1;
	for (int y = 0; y < g->bbx_h; y++) {
		for (int x = 0; x < g->bbx_w; x++) {
			if (g->bits[y * g->bbx_w + x]) {
				left = x < left ? x : left;
				right = x > right ? x : right;
				top = y < top ? y : top;
				bottom = y > bottom ? y : bottom;
			}
		}
	}
	memset(ink, 0, sizeof(*ink));
	ink->advance = g->dwidth;
	if (right < 0) {
		return;
	}
	ink->w = right - left + 1;
	ink->h = bottom - top + 1;
	// BBX's offsets put the box's lower-left dot bbx_x right of the pen and bbx_y above the baseline (BDF 2.2), so
	// its top row is bbx_y + bbx_h - 1 rows above the baseline's row, which is the first row under it here.
	ink->x0 = g->bbx_x + left;
	ink->y0 = -(g->bbx_y + g->bbx_h) + top;
	ink->coverage = (uint8_t *)fontfile_alloc((size_t)ink->w * (size_t)ink->h, 1);
	for (int y = 0; y < ink->h; y++) {
		for (int x = 0; x < ink->w; x++) {
			ink->coverage[y * ink->w + x] = g->bits[(top + y) * g->bbx_w + left + x] ? FONTFILE_COVERAGE_FULL : 0;
		}
	}
}

// ---- placing ----

// A dot's palette index: BDF's dots and a 1-bit cut are on (1) or off; at 4 bits the coverage is cut to 16
// levels, rounded to the nearest, and level k is index k.
static uint8_t
dot_index(int coverage, const FontFileOptions *options, int outline)
{
	if (!outline || options->levels == FONTFILE_LEVELS_1BIT) {
		int threshold = outline ? options->threshold : 1;
		return coverage >= threshold ? 1 : 0;
	}
	int top = FONTFILE_LEVELS_4BIT - 1;
	return (uint8_t)((coverage * top + FONTFILE_COVERAGE_FULL / 2) / FONTFILE_COVERAGE_FULL);
}

// The palette: index 0 the transparent code, index k of L levels a grey of k / (L - 1), white at the top; a game
// that wants another colour passes its own palette to text_vdp1_load.
static void
palette_fill(uint16_t *palette, int levels)
{
	memset(palette, 0, FONTFILE_LEVELS_4BIT * sizeof(uint16_t));
	for (int k = 1; k < levels; k++) {
		int grey = (k * FONTFILE_COVERAGE_FULL + (levels - 1) / 2) / (levels - 1);
		uint16_t five = (uint16_t)(grey >> RGB_TO_5BIT);
		palette[k] = (uint16_t)(RGB1555_OPAQUE | (five << RGB1555_BLUE_SHIFT) | (five << RGB1555_GREEN_SHIFT) | five);
	}
}

// Places every glyph's ink in its cell (the file's header comment), checking the cell and the advances.
static int
place(const char *path, const char *chars_path, const Chars *chars, Ink *inks, int ascent, int descent,
    const FontFileOptions *options, int outline, FontFile *font)
{
	int origin = 0;
	int baseline = ascent > 0 ? ascent : 0;
	int below = descent > 0 ? descent : 0;
	int widest = 0;
	int widest_i = -1;
	int tallest_i = -1;
	for (int i = 0; i < chars->count; i++) {
		const Ink *k = &inks[i];
		if (k->advance < 0 || k->advance > FONT_ADVANCE_MAX) {
			char why[64];
			snprintf(why, sizeof(why), "has an advance of %d dots, past text.h's 0 to %d", k->advance,
				FONT_ADVANCE_MAX);
			error_glyph(path, chars_path, chars, i, why);
			return 1;
		}
		if (!k->w) {
			continue;
		}
		if (-k->x0 > origin) {
			origin = -k->x0;
		}
		if (-k->y0 > baseline) {
			baseline = -k->y0;
		}
		if (k->y0 + k->h > below) {
			below = k->y0 + k->h;
		}
		// The cell's height is the highest dot over the lowest one: a refusal names the glyph that spans most rows.
		if (tallest_i < 0 || k->h > inks[tallest_i].h) {
			tallest_i = i;
		}
	}
	for (int i = 0; i < chars->count; i++) {
		if (inks[i].w && origin + inks[i].x0 + inks[i].w > widest) {
			widest = origin + inks[i].x0 + inks[i].w;
			widest_i = i;
		}
	}
	int cell_w = (widest + FONT_GLYPH_STEP - 1) / FONT_GLYPH_STEP * FONT_GLYPH_STEP;
	if (cell_w == 0) {
		cell_w = FONT_GLYPH_STEP;
	}
	int cell_h = baseline + below;
	if (cell_h == 0) {
		cell_h = 1;
	}
	if (cell_w > FONT_GLYPH_WIDTH_MAX) {
		char why[96];
		snprintf(why, sizeof(why), "reaches %d dots across, past the widest glyph a VDP1 character and text.h take (%d)",
			widest, FONT_GLYPH_WIDTH_MAX);
		error_glyph(path, chars_path, chars, widest_i, why);
		return 1;
	}
	if (cell_h > FONT_GLYPH_HEIGHT_MAX) {
		char why[96];
		snprintf(why, sizeof(why), "makes the glyph %d rows high, past a VDP1 character's %d", cell_h,
			FONT_GLYPH_HEIGHT_MAX);
		error_glyph(path, chars_path, chars, tallest_i < 0 ? 0 : tallest_i, why);
		return 1;
	}
	// A cell asked for must hold every glyph where the baseline and the pen put it.
	if (options->cell_w) {
		for (int i = 0; i < chars->count; i++) {
			const Ink *k = &inks[i];
			if (!k->w) {
				continue;
			}
			if (origin + k->x0 + k->w > options->cell_w || baseline + k->y0 + k->h > options->cell_h ||
			    baseline + k->y0 < 0) {
				char why[128];
				snprintf(why, sizeof(why), "has dots in columns %d to %d and rows %d to %d, past the %dx%d glyph",
					origin + k->x0, origin + k->x0 + k->w - 1, baseline + k->y0, baseline + k->y0 + k->h - 1,
					options->cell_w, options->cell_h);
				error_glyph(path, chars_path, chars, i, why);
				return 1;
			}
		}
		cell_w = options->cell_w;
		cell_h = options->cell_h;
	}

	font->count = chars->count;
	font->cell_w = cell_w;
	font->cell_h = cell_h;
	font->baseline = baseline;
	font->origin_x = origin;
	font->dots = (uint8_t *)fontfile_alloc((size_t)chars->count * (size_t)cell_w * (size_t)cell_h, 1);
	font->advance = (int *)fontfile_alloc((size_t)chars->count, sizeof(int));
	palette_fill(font->palette, outline ? options->levels : FONTFILE_LEVELS_1BIT);
	for (int i = 0; i < chars->count; i++) {
		const Ink *k = &inks[i];
		uint8_t *cell = font->dots + (size_t)i * (size_t)cell_w * (size_t)cell_h;
		font->advance[i] = k->advance;
		for (int y = 0; y < k->h; y++) {
			for (int x = 0; x < k->w; x++) {
				cell[(baseline + k->y0 + y) * cell_w + origin + k->x0 + x] =
				    dot_index(k->coverage[y * k->w + x], options, outline);
			}
		}
	}
	return 0;
}

static void
inks_free(Ink *inks, int count)
{
	for (int i = 0; i < count; i++) {
		free(inks[i].coverage);
	}
	free(inks);
}

static int
read_bdf(const char *path, const char *chars_path, const Chars *chars, const FontFileOptions *options, FontFile *font)
{
	Bdf bdf;
	if (bdf_read(path, &bdf)) {
		return 1;
	}
	Ink *inks = (Ink *)fontfile_alloc((size_t)chars->count, sizeof(Ink));
	int failed = 1;
	for (int i = 0; i < chars->count; i++) {
		const BdfGlyph *g = bdf_find(&bdf, chars->points[i]);
		if (!g) {
			error_glyph(path, chars_path, chars, i, "has no glyph in the font");
			goto done;
		}
		if (g->dwidth < 0) {
			error_glyph(path, chars_path, chars, i, "has no DWIDTH");
			goto done;
		}
		bdf_ink(g, &inks[i]);
	}
	failed = place(path, chars_path, chars, inks, bdf.ascent, bdf.descent, options, 0, font);

done:
	inks_free(inks, chars->count);
	bdf_free(&bdf);
	return failed;
}

// ---- outline ----

static int
read_outline(const char *path, const char *chars_path, const Chars *chars, const FontFileOptions *options,
    FontFile *font)
{
	size_t size = 0;
	uint8_t *data = file_read(path, &size);
	if (!data) {
		fprintf(stderr, "satasset: %s: cannot read\n", path);
		return 1;
	}
	stbtt_fontinfo info;
	int offset = stbtt_GetFontOffsetForIndex(data, OUTLINE_FONT_INDEX);
	if (offset < 0 || !stbtt_InitFont(&info, data, offset) || !info.head) {
		fprintf(stderr, "satasset: %s: not a TrueType or OpenType font stb_truetype reads\n", path);
		free(data);
		return 1;
	}
	// The em is size dots, as a type size in dots is meant (stb_truetype's ScaleForMappingEmToPixels): the
	// advances are the file's units scaled to it and rounded to whole dots, half up, in integers so every host
	// gives the same.
	if ((size_t)info.head + HEAD_UNITS_PER_EM + 1 >= size) {
		fprintf(stderr, "satasset: %s: its 'head' table is cut short\n", path);
		free(data);
		return 1;
	}
	int units_per_em = (data[info.head + HEAD_UNITS_PER_EM] << 8) | data[info.head + HEAD_UNITS_PER_EM + 1];
	if (units_per_em == 0) {
		fprintf(stderr, "satasset: %s: its 'head' table gives 0 units to the em\n", path);
		free(data);
		return 1;
	}
	float scale = stbtt_ScaleForMappingEmToPixels(&info, (float)options->size);
	int ascender;
	int descender;
	int line_gap;
	stbtt_GetFontVMetrics(&info, &ascender, &descender, &line_gap);
	// hhea's ascender and descender at the size, rounded out to whole rows.
	int ascent = (ascender * options->size + units_per_em - 1) / units_per_em;
	int descent = (-descender * options->size + units_per_em - 1) / units_per_em;

	Ink *inks = (Ink *)fontfile_alloc((size_t)chars->count, sizeof(Ink));
	int failed = 1;
	for (int i = 0; i < chars->count; i++) {
		int glyph = stbtt_FindGlyphIndex(&info, (int)chars->points[i]);
		if (glyph == OUTLINE_NO_GLYPH) {
			error_glyph(path, chars_path, chars, i, "has no glyph in the font");
			goto done;
		}
		int advance_units;
		int lsb;
		stbtt_GetGlyphHMetrics(&info, glyph, &advance_units, &lsb);
		Ink *k = &inks[i];
		k->advance = (advance_units * options->size * 2 + units_per_em) / (units_per_em * 2);
		int x0;
		int y0;
		int x1;
		int y1;
		stbtt_GetGlyphBitmapBox(&info, glyph, scale, scale, &x0, &y0, &x1, &y1);
		if (x1 > x0 && y1 > y0) {
			k->x0 = x0;
			k->y0 = y0;
			k->w = x1 - x0;
			k->h = y1 - y0;
			k->coverage = (uint8_t *)fontfile_alloc((size_t)k->w * (size_t)k->h, 1);
			stbtt_MakeGlyphBitmap(&info, k->coverage, k->w, k->h, k->w, scale, scale, glyph);
		}
	}
	failed = place(path, chars_path, chars, inks, ascent, descent, options, 1, font);

done:
	inks_free(inks, chars->count);
	free(data);
	return failed;
}

int
fontfile_read(const char *path, const char *chars_path, const Chars *chars, const FontFileOptions *options,
    FontFile *font)
{
	memset(font, 0, sizeof(*font));
	if (fontfile_is_bdf(path)) {
		return read_bdf(path, chars_path, chars, options, font);
	}
	return read_outline(path, chars_path, chars, options, font);
}

void
fontfile_free(FontFile *font)
{
	free(font->dots);
	free(font->advance);
	memset(font, 0, sizeof(*font));
}
