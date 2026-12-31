/**
 *    Name:         satasset.c
 *    Description:  Converts a source asset into the C the Saturn program compiles in: a PNG into RGB1555
 *                  pixels as the VDP draws them (#33), into pal4/pal8 indexed pixels and the palette
 *                  bank they read (#83), into a VDP2 tile set and its map, or a sprite sheet into VDP1
 *                  characters (#129); a sheet of glyphs, a BDF font or a TrueType/OpenType font rasterized by
 *                  stb_truetype (fontfile.c, #695), and its characters file into a font: 4-bit glyphs,
 *                  a sorted table from code point to glyph and optional widths, and a game's strings from
 *                  PO files into a table, in po.c (#38); a 3D model into
 *                  libmic3d's mesh, in model.c (#85); a WAV into the SCSP's PCM samples, in pcm.c (#84); a .mid
 *                  and its .sf2, or a tracker's module (#707), into a song for Janus's sound driver, in song.c (#107);
 *                  any audio file into a QOA
 *                  file, in qoa.c (#50). A Tiled map, an LDtk level or an Aseprite sprite is a picture to every
 *                  picture format, and has its objects, its collision and its tags besides (editor.h, #691).
 *    Version:      0.13.0
 *    Created:      18-11-2026
 *    Modified:     31-12-2026 (0.13.0: pcmfile, a file of samples a stream plays, pcm_stream.c, #1265);
 *    Modified:     27-12-2026 (#1077: --map, several pictures into one tile set);
 *    Modified:     27-12-2026 (#28: --reload, and the layout in the headers of --disc and --reload);
 *                  24-12-2026 (#691: Tiled, LDtk and Aseprite files; --plane; an error names its tile or frame);
 *                  24-12-2026 (#696: Japanese text: Shift-JIS files, a font of only the characters the strings use);
 *                  24-12-2026 (#913: --disc, the converted data as a file for the disc; #707: song takes a MOD, XM, S3M or IT);
 *                  22-12-2026 (#974: pcm and song take a sample to the lowest rate that keeps it, rate.c);
 *                  21-12-2026 (#352: the console reads a character from CMDSRCA * 8 whatever its low bits);
 *                  12-12-2026 (#695: fonts from BDF and TTF/OTF files, glyphs past 8x16)
 *    Author:       Sebastian Toyos
 *
 *    Usage: satasset <format> <input.png> <output.c> <output.h> <symbol> [options]
 *           satasset font <sheet.png|font.bdf|font.ttf|font.otf> <chars.txt> <output.c> <output.h> <symbol>
 *           [--glyph WxH] [--widths] [--size <dots>] [--levels 2|16] [--threshold <1-255>]
 *           satasset strings <chars.txt> <output.c> <output.h> <symbol> <language.po>... [--cache <glyphs>]
 *           [--encoding utf-8|shift_jis] (po.c)
 *           satasset characters <output.txt> <language.po>... [--with <chars.txt>] [--encoding ...] (po.c, #696)
 *           satasset song <input.mid> <output.c> <output.h> <symbol> --soundfont <file.sf2> [--driver <driver.bin>]
 *           [--rate <hz>|auto] [--loss <dB>] [--silence <dB>] (song.c)
 *           satasset song <input.mod|xm|s3m|it> <output.c> <output.h> <symbol> [--voices <1-32>] [the same but --soundfont]
 *           satasset qoa <input audio> <output.qoa> <output.h> <symbol> [--rate <hz>] [--channels 1|2]
 *           [--wav <decoded.wav>] [--pcm <encoded.wav>] (qoa.c)
 *           satasset objects|grid <map.tmj|map.tmx|file.ldtk> <output.c> <output.h> <symbol> [--layer <name>]
 *           [--level <name>] and satasset animation <sprite.aseprite> <output.c> <output.h> <symbol> [--hz 50|60]
 *           (editor_out.c)
 *           <format> is rgb555, pal4, pal8, tile4, tile8, sprite4, sprite8 or sprite16, mesh with an OBJ
 *           model as the input (model.c), or pcm with a WAV as the input and [--rate <hz>|auto] [--loss <dB>]
 *           [--silence <dB>] [--loop <first>] [--channels 1] (pcm.c).
 *           tile4, tile8:  --cell 8|16   the tile's side in dots (default 8)
 *                          --no-flip     equal tiles only, never equal under a flip
 *                          --plane WxH   the map must fit in a plane of 1x1, 2x1 or 2x2 pages of 512 dots
 *                                        (without it a map may be larger: a game streams it)
 *                          --map N PIC   one more picture over the same tile set, any number of them (#1077): its
 *                                        map is <symbol>_N_map, its sizes <SYMBOL>_N_..., and a tile equal to one
 *                                        of a picture before it is that one. --layer and --level after it are its
 *           sprite*:       --frame WxH   the sheet's frames, left to right, top to bottom (default: the
 *                                        whole sheet is one frame; an Aseprite sprite's, its canvas)
 *           a .tmj, .tmx, .ldtk, .ase or .aseprite input:
 *                          --layer NAME  one tile layer, visible or not (default: the visible ones, as the
 *                                        editor draws them)
 *                          --level NAME  LDtk: the level, when the file has several
 *                          --depfile P   the files the conversion read, as a make rule
 *           font:          --glyph WxH   the glyph's size: W a multiple of 8 up to 248, H up to 255 (a sheet's
 *                                        default 8x8; a font file's the smallest that holds its glyphs)
 *                          --widths      each glyph's width too: a sheet's from the columns it uses, a font
 *                                        file's its advance
 *                          --only FILE   a sheet's: only the glyphs of the characters in FILE (#696)
 *                          --cache N     the font is drawn from a cache of N glyphs (text_cache.h, #696): only
 *                                        those have to fit in VDP1 VRAM
 *                          --encoding E  the characters file's: utf-8 (default) or shift_jis
 *                          --size N      TTF/OTF: N dots to the em (required)
 *                          --levels L    TTF/OTF: 16 levels of coverage (default) or 2
 *                          --threshold T TTF/OTF at --levels 2: a dot is on from coverage T of 255 (default 128)
 *           satasset --disc <any of the above but strings and qoa>: <output.c> is a file for the disc, the C file's
 *           arrays one after another in the SH-2's bytes, and the header says where each one is (disc.c, #913)
 *           satasset --reload <a picture's format or font>: the C and the header of the format, with arrays the program
 *           can write again and <symbol>_reload, which says so to the PC link's server, and beside the C file, with
 *           .bin for its .c, the bytes janus reload sends (disc.c, #28)
 *           --disc's and --reload's headers have <SYMBOL>_LAYOUT, a CRC-32 of the rest of the header
 *    Exit: 0 written, 1 the input could not be converted, 2 a usage error.
 *
 *    Written from the hardware's formats, not from libyaul's satconv (GPLv3), whose code was not read
 *    (Sebas, 20-11-2026; docs/decisions.md).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "stb_image.h"
#include "pixel.h"
#include "bones_mesh.h"
#include "model.h"
#include "pcm.h"
#include "pcm_stream.h"
#include "qoa.h"
#include "rate.h"
#include "chars.h"
#include "editor.h"
#include "disc.h"
#include "fontfile.h"
#include "po.h"
#include "song.h"
#include "symbol.h"

// A sanity bound of this tool, not of the hardware: no Saturn screen or VRAM holds more.
#define MAX_SIDE 4096
// Values on each line of the generated array.
#define VALUES_PER_LINE 8
// The palette formats' index 0 is the transparent code: the VDP2 draws no pixel for dot 0 while the layer's
// transparency is on (htmlsaturn vdp2.js, _fetchPixelCell) and the VDP1 none while SPD is off (vdp1.js), so a
// bank holds one fewer usable colour.
#define TRANSPARENT_INDEX 0
// pal4: 4 bits a pixel, 16 colours a bank, two pixels a byte.
#define PAL4_BPP 4
#define PAL4_COLORS 16
#define PAL4_PIXELS_PER_BYTE 2
// pal8: 8 bits a pixel, 256 colours a bank, one pixel a byte.
#define PAL8_BPP 8
#define PAL8_COLORS 256
// sprite16: the VDP1's RGB colour mode, one RGB1555 word a pixel.
#define RGB_BPP 16
// A pal4 pixel sits in a nibble; the left (even x) pixel in the high one, which is where the VDP2 reads it.
#define NIBBLE_BITS 4
#define NIBBLE_MASK 0xF
#define BYTE_BITS 8
// The largest symbol_upper this tool accepts.
#define SYMBOL_MAX 256
// The same for the name of a map over another picture's tiles (--map).
#define MAP_NAME_MAX 64
// Room for what an editor calls a tile, in a message.
#define WHERE_MAX 256
// The ways a generated array prints a value.
#define FMT_BYTE "0x%02X"
#define FMT_WORD "0x%04X"
#define FMT_LONG "0x%08lX"

// The VDP2 cell: 8x8 dots. A 16x16 tile is the 2x2 character: four cells, upper left, upper right, lower
// left, lower right, one after another in VRAM (htmlsaturn vdp2.js, _pixelTile, 16x16: the right half adds 8
// rows, the lower half 16).
#define CELL_SIDE 8
#define TILE_SIDE_2X2 16
// A page of a plane, and the most pages a side of one has (ST-058-R2, chapter 4: page and plane).
#define PAGE_DOTS 512
#define PLANE_PAGES 2

// The map is the VDP2's two-word pattern name data, one long word a cell (VDP2 User's Manual, pattern name
// data; Janus's VDP2_SCRN_PND_CONFIG_8; htmlsaturn vdp2.js, _pixelTile, two words): vertical flip bit 31,
// horizontal flip bit 30, the palette number in bits 22-16 and the character number in bits 14-0. The
// character number counts 32 bytes of VRAM, the palette number banks of 16 colours (a 256-colour bank is 16
// of them: the VDP2 reads bits 22-20 only). satasset writes both relative to the tile set's first character
// and the asset's first palette; the layer adds where it puts them (docs/decisions.md, #129).
#define PND_VFLIP 0x80000000UL
#define PND_HFLIP 0x40000000UL
#define PND_PALETTE_SHIFT 16
#define PND_PALETTE_MAX 0x7F
#define PND_CHAR_MAX 0x7FFF
#define PND_CHAR_BYTES 32
#define PND_PALETTE_COLORS 16

// The VDP1 character: CMDSIZE holds the width divided by 8 in bits 13-8 and the height in bits 7-0 (VDP1
// User's Manual, character size; htmlsaturn vdp1.js, _commandCost), so a character is a multiple of 8 dots
// wide, at most 63 * 8, and at most 255 rows. CMDSRCA holds the character's address divided by 8 with its low
// two bits 0 (ST-013-R3 6.5, p. 103), so a character starts on 20H bytes and each frame is padded to that: a
// sheet copied as it is keeps every frame where the draw list takes it (#352).
// The console doesn't need the 20H: a US Model 2 reads a character from CMDSRCA * 8 whatever CMDSRCA's low two bits
// (sdk/tests/vdp1_srca, 21-12-2026: top bars of 1, 2, 3, 4, 5 and 9 dots at +0, +1, +2, +3, +4 and +8). The
// padding stays at the manual's 20H, as one console revision isn't every one (#352).
#define VDP1_WIDTH_STEP 8
#define VDP1_WIDTH_MAX (0x3F * VDP1_WIDTH_STEP)
#define VDP1_HEIGHT_MAX 0xFF
#define VDP1_CHAR_ALIGN 0x20

// A font's glyph is a VDP1 character of 4 bits a dot (#38, #695): a multiple of 8 dots wide, up to
// FONT_GLYPH_WIDTH_MAX, and up to FONT_GLYPH_HEIGHT_MAX rows (fontfile.h). At 8 dots across, a VDP1 character's
// rows (row after row, 4 bytes each) are the VDP2's cells stacked: an 8x16 glyph is the upper cell's 32 bytes,
// then the lower one's, so the same bytes are a VDP1 sprite and two VDP2 characters. A wider glyph would be a
// VDP2 2x2 character, whose cells go upper left, upper right (CELL_SIDE above), not row after row, so only the
// VDP1 draws it (text.h; docs/decisions.md).
#define FONT_FORMAT "font"
#define FONT_GLYPH_WIDTH_DEFAULT CELL_SIDE
#define FONT_GLYPH_HEIGHT_DEFAULT CELL_SIDE
// A glyph 8 dots wide is one VDP2 character per 8 rows, and the pattern name numbers at most PND_CHAR_MAX + 1 of
// them, so a font larger than that can't be put in a plane whole.
#define FONT_CELLS_MAX (PND_CHAR_MAX + 1)
// text.h's glyph count and glyph numbers are 16 bits (text_font_t.glyph_count, char_glyphs).
#define FONT_GLYPHS_MAX 0xFFFF
// VDP1 VRAM is 000000H to 07FFFFH, 4 Mbit (ST-013-R3, Figure 2.1 Address Map, p. 18), and a command table is
// fetched from 00000H every frame (5.4 Command Tables, p. 66): a font's glyphs and its lookup table
// (text_vdp1_load; sprite_vram.h, SPRITE_VRAM_LUT_SIZE) have the rest at most.
#define VDP1_VRAM_SIZE 0x80000
#define VDP1_COMMAND_SIZE 0x20
#define FONT_LUT_SIZE 0x20
#define FONT_VRAM_MAX (VDP1_VRAM_SIZE - VDP1_COMMAND_SIZE - FONT_LUT_SIZE)
// The arguments of font: the format, the sheet or font file, the characters file, the two outputs and the symbol.
#define FONT_ARGS 7
// The glyph's --glyph text: "<w>x<h>", at most this long.
#define FONT_GLYPH_ARG_MAX 16

// What a format turns the picture into.
typedef enum {
	KIND_RGB,
	KIND_PAL,
	KIND_TILE,
	KIND_SPRITE
} Kind;

// A format the tool writes: its name, what it makes, its bits a pixel (0 for rgb555) and the colours of its
// bank (0 for the RGB ones).
typedef struct {
	const char *name;
	Kind kind;
	int bpp;
	int colors;
} Format;

static const Format FORMATS[] = {
	{ "rgb555", KIND_RGB, 0, 0 },
	{ "pal4", KIND_PAL, PAL4_BPP, PAL4_COLORS },
	{ "pal8", KIND_PAL, PAL8_BPP, PAL8_COLORS },
	{ "tile4", KIND_TILE, PAL4_BPP, PAL4_COLORS },
	{ "tile8", KIND_TILE, PAL8_BPP, PAL8_COLORS },
	{ "sprite4", KIND_SPRITE, PAL4_BPP, PAL4_COLORS },
	{ "sprite8", KIND_SPRITE, PAL8_BPP, PAL8_COLORS },
	{ "sprite16", KIND_SPRITE, RGB_BPP, 0 },
};

// A picture cut into tiles, and its map (tile4, tile8): the asset's own, and one for each --map (#1077).
typedef struct {
	const char *name;    // --map's; NULL for the asset's own
	const char *input;
	const char *layer;
	const char *level;
	char upper[MAP_NAME_MAX];
	uint16_t *rgb;       // w * h RGB1555 words, rows top to bottom
	int w;
	int h;
	EditorPicture editor; // what an editor's file says of it beyond its dots (#691); zeros for a PNG
	int map_w;           // cells across: w / side
	int map_h;           // cells down: h / side
	uint32_t *map;       // map_w * map_h pattern names, rows top to bottom
} TilePicture;

// The tile set of one picture or of several (tile4, tile8).
typedef struct {
	int tiles;           // distinct tiles kept
	int tile_size;       // bytes a tile: side * side * bpp / 8
	uint16_t *data;      // tiles * tile_size bytes, one byte a value, the tiles in the order they were kept
	int palettes;        // banks used
	uint16_t *palette;   // palettes * colors words, every bank whole
} TileSet;

// A sprite sheet cut into VDP1 characters (sprite4, sprite8, sprite16).
typedef struct {
	int frame_w;         // the frame's width padded up to VDP1_WIDTH_STEP
	int frame_h;
	int frames;
	int frame_size;      // bytes a frame takes, padded up to VDP1_CHAR_ALIGN
	int data_len;        // values in data: frames * frame_size bytes, or half as many words for sprite16
	uint16_t *data;      // one byte a value (sprite4, sprite8) or one RGB1555 word a value (sprite16)
	uint16_t *palette;   // colors words, the whole bank (sprite4, sprite8; NULL for sprite16)
} SpriteSheet;

static void
die_usage(void)
{
	fprintf(stderr, "usage: satasset <format> <input.png> <output.c> <output.h> <symbol> [--cell 8|16] [--no-flip] [--plane 1x1|2x1|2x2] [--map <name> <picture>]... [--frame WxH]\n");
	fprintf(stderr, "       satasset <format> <map.tmj|map.tmx|levels.ldtk|sprite.aseprite> ... [--layer <name>] [--level <name>] [--depfile <path>]\n");
	fprintf(stderr, "       satasset objects|grid <map.tmj|map.tmx|levels.ldtk> <output.c> <output.h> <symbol> [--layer <name>] [--level <name>]\n");
	fprintf(stderr, "       satasset animation <sprite.aseprite> <output.c> <output.h> <symbol> [--hz 50|60]\n");
	fprintf(stderr, "       satasset font <sheet.png> <chars.txt> <output.c> <output.h> <symbol> [--glyph 8x8|8x16] [--widths]\n");
	fprintf(stderr, "       satasset strings <chars.txt> <output.c> <output.h> <symbol> <language.po>... [--cache <glyphs>]\n");
	fprintf(stderr, "       satasset characters <output.txt> <language.po>... [--with <chars.txt>]\n");
	fprintf(stderr, "       satasset pcm <input> <output.c> <output.h> <symbol> " RATE_USAGE " [--loop <first>] [--channels 1]\n");
	fprintf(stderr, "       satasset pcmfile <input> <output> <output.h> <symbol> [--bits 8|16] [--rate <hz>] [--channels 1|2]\n");
	fprintf(stderr, "       satasset song <input.mid> <output.c> <output.h> <symbol> --soundfont <file.sf2> [--driver <driver.bin>] " RATE_USAGE "\n");
	fprintf(stderr, "       satasset song <input.mod|xm|s3m|it> <output.c> <output.h> <symbol> [--voices <1-32>] [--driver <driver.bin>] " RATE_USAGE "\n");
	exit(2);
}

static void
die_write(const char *path)
{
	fprintf(stderr, "satasset: %s: cannot write\n", path);
	exit(1);
}

static void
die_memory(void)
{
	fprintf(stderr, "satasset: out of memory\n");
	exit(1);
}

static void *
alloc_or_die(size_t count, size_t size)
{
	void *p = calloc(count ? count : 1, size);
	if (!p) {
		die_memory();
	}
	return p;
}

static const char *
basename_of(const char *path)
{
	const char *p = path;
	const char *last = path;
	while (*p) {
		if (*p == '/' || *p == '\\') {
			last = p + 1;
		}
		p++;
	}
	return last;
}

static void
to_upper(char *s)
{
	while (*s) {
		if (*s >= 'a' && *s <= 'z') {
			*s = (char)(*s - 'a' + 'A');
		}
		s++;
	}
}

// A positive decimal number and nothing else; -1 otherwise.
static int
parse_count(const char *s)
{
	if (!s || !*s) {
		return -1;
	}
	long v = 0;
	for (const char *p = s; *p; p++) {
		if (*p < '0' || *p > '9') {
			return -1;
		}
		v = v * 10 + (*p - '0');
		if (v > MAX_SIDE) {
			return -1;
		}
	}
	return v > 0 ? (int)v : -1;
}

// "<w>x<h>", two positive numbers; 1 when it isn't.
static int
parse_size(const char *v, int *w, int *h)
{
	const char *x = strchr(v, 'x');
	char wtext[16];
	if (!x || (size_t)(x - v) >= sizeof(wtext)) {
		return 1;
	}
	memcpy(wtext, v, (size_t)(x - v));
	wtext[x - v] = '\0';
	*w = parse_count(wtext);
	*h = parse_count(x + 1);
	return *w < 0 || *h < 0;
}

// Index 0 is the transparent code; opaque words take indices from 1 in the order they first appear in
// words[], and two pixels with the same word share one index. palette gets colors entries, the unused ones
// the transparent code, so a program copies the bank whole. Returns 0, or 1 when more than colors - 1
// opaque words appear, with *at the one that is too many.
static int
index_words(const uint16_t *words, int count, int colors, uint16_t *indices, uint16_t *palette, int *at)
{
	int palette_len = 1;
	palette[0] = RGB1555_TRANS;
	for (int i = 0; i < count; i++) {
		uint16_t word = words[i];
		if (word == RGB1555_TRANS) {
			indices[i] = TRANSPARENT_INDEX;
			continue;
		}
		int idx = -1;
		for (int j = 1; j < palette_len; j++) {
			if (palette[j] == word) {
				idx = j;
				break;
			}
		}
		if (idx < 0) {
			if (palette_len >= colors) {
				*at = i;
				return 1;
			}
			palette[palette_len] = word;
			idx = palette_len;
			palette_len++;
		}
		indices[i] = (uint16_t)idx;
	}
	for (int j = palette_len; j < colors; j++) {
		palette[j] = RGB1555_TRANS;
	}
	return 0;
}

// Indices into bytes: pal8 one a byte; pal4 two a byte, the left (even) one in the high nibble, which is
// where the VDP2 reads an even x from (htmlsaturn vdp2.js, _fetchPixelCell, 16 colours) and the VDP1 too
// (vdp1.js, _readPattern16). count is even for 4 bits. Returns the bytes written.
static int
pack_indices(const uint16_t *indices, int count, int bpp, uint16_t *bytes)
{
	if (bpp == PAL4_BPP) {
		for (int i = 0; i < count / PAL4_PIXELS_PER_BYTE; i++) {
			bytes[i] = (uint16_t)((indices[i * PAL4_PIXELS_PER_BYTE] << NIBBLE_BITS) |
				indices[i * PAL4_PIXELS_PER_BYTE + 1]);
		}
		return count / PAL4_PIXELS_PER_BYTE;
	}
	for (int i = 0; i < count; i++) {
		bytes[i] = indices[i];
	}
	return count;
}

// The first tile kept that the grid equals once flipped as asked (hflip mirrors x, vflip mirrors y), or -1
// when none does; which flip bits the map gets is the caller's, this only finds the tile.
static int
tile_find(const uint16_t *tiles, int count, int dots, const uint16_t *grid, int side, int hflip, int vflip)
{
	for (int i = 0; i < count; i++) {
		const uint16_t *kept = tiles + (size_t)i * dots;
		int same = 1;
		for (int y = 0; y < side && same; y++) {
			for (int x = 0; x < side; x++) {
				int sx = hflip ? side - 1 - x : x;
				int sy = vflip ? side - 1 - y : y;
				if (grid[sy * side + sx] != kept[y * side + x]) {
					same = 0;
					break;
				}
			}
		}
		if (same) {
			return i;
		}
	}
	return -1;
}

// The place of a word in a bank, or -1 when the bank does not hold it.
static int
bank_index(const uint16_t *bank, int count, uint16_t word)
{
	for (int i = 0; i < count; i++) {
		if (bank[i] == word) {
			return i;
		}
	}
	return -1;
}

// Whether a bank of count words and a tile's colours (seen, distinct) together fit in the colors - 1 a bank
// holds: the tile's colours the bank lacks are the ones it would have to take.
static int
bank_fits(const uint16_t *bank, int count, const uint16_t *seen, int seen_count, int colors)
{
	int need = count;
	for (int i = 0; i < seen_count; i++) {
		if (bank_index(bank, count, seen[i]) < 0) {
			need++;
		}
	}
	return need <= colors - 1;
}

// What an editor's file says of the asset's picture beyond its dots (#691); zeros for a PNG.
static EditorPicture editor;

// Cuts the pictures into side x side tiles (side is CELL_SIDE or TILE_SIDE_2X2), all into one set, fills ts and each
// picture's map and returns 0; prints why to stderr and returns 1 when it cannot. The pictures go in their order, so the
// set begins with the tiles the first alone gives, and that one's map is the one it has alone.
static int
tile_set_build(TileSet *ts, const Format *format, TilePicture *pictures, int count, int side, int flip)
{
	int max_tiles = 0;   // each cell adds at most one tile and one bank
	for (int i = 0; i < count; i++) {
		TilePicture *p = &pictures[i];
		// An editor's tile that isn't whole cells would be cut into tiles it doesn't have.
		if (p->editor.cell_w % side != 0 || p->editor.cell_h % side != 0) {
			fprintf(stderr, "satasset: %s: its tiles are %dx%d dots, not a whole number of %d-dot cells\n", p->input,
				p->editor.cell_w, p->editor.cell_h, side);
			return 1;
		}
		// A tile straddling the picture's edge would need dots the picture does not have.
		if (p->w % side != 0 || p->h % side != 0) {
			fprintf(stderr, "satasset: %s: %dx%d is not a whole number of %d-dot tiles\n", p->input, p->w, p->h, side);
			return 1;
		}
		p->map_w = p->w / side;
		p->map_h = p->h / side;
		p->map = (uint32_t *)alloc_or_die((size_t)p->map_w * p->map_h, sizeof(uint32_t));
		max_tiles += p->map_w * p->map_h;
	}

	int colors = format->colors;
	int bpp = format->bpp;
	// A pattern name's palette number counts 16-colour banks: a 256-colour bank is 16 of them, so a bank of
	// this format takes colors / PND_PALETTE_COLORS numbers and only (PND_PALETTE_MAX + 1) of them fit (the
	// VDP2 reads bits 22-20 only).
	int units = colors / PND_PALETTE_COLORS;
	int most_banks = (PND_PALETTE_MAX + 1) / units;
	// The character number counts 32 bytes of VRAM, so a tile takes this many of them.
	int chars = side * side * bpp / BYTE_BITS / PND_CHAR_BYTES;
	int dots = side * side;

	uint16_t *tiles = (uint16_t *)alloc_or_die((size_t)max_tiles * dots, sizeof(uint16_t));
	uint16_t *bank_words = (uint16_t *)alloc_or_die((size_t)max_tiles * (colors - 1), sizeof(uint16_t));
	int *bank_counts = (int *)alloc_or_die((size_t)max_tiles, sizeof(int));
	// A tile is at most the 16x16 one, so its words, its indices and its colours are local.
	uint16_t words[TILE_SIDE_2X2 * TILE_SIDE_2X2];
	uint16_t grid[TILE_SIDE_2X2 * TILE_SIDE_2X2];
	uint16_t seen[PAL8_COLORS];
	int tiles_kept = 0;
	int banks = 0;
	int failed = 0;
	char where[WHERE_MAX];

	for (int at = 0; at < count && !failed; at++) {
		const TilePicture *p = &pictures[at];
		const uint16_t *rgb = p->rgb;
		const char *input = p->input;
		int w = p->w;
		for (int ty = 0; ty < p->h && !failed; ty += side) {
			for (int tx = 0; tx < w; tx += side) {
				editor_where(&p->editor, tx, ty, where, sizeof(where));
				// The tile's words, row by row.
				for (int y = 0; y < side; y++) {
					for (int x = 0; x < side; x++) {
						words[y * side + x] = rgb[(ty + y) * w + tx + x];
					}
				}
				// Its colours: the words other than the transparent code, once each, in the order they first
				// appear in the tile.
				int seen_count = 0;
				for (int i = 0; i < dots; i++) {
					uint16_t word = words[i];
					if (word == RGB1555_TRANS) {
						continue;
					}
					int dup = 0;
					for (int j = 0; j < seen_count; j++) {
						if (seen[j] == word) {
							dup = 1;
							break;
						}
					}
					if (!dup) {
						if (seen_count >= colors - 1) {
							fprintf(stderr, "satasset: %s: a tile with more than %d colours at column %d, row %d%s (index 0 is "
								"the transparent code)\n", input, colors - 1, tx / side, ty / side, where);
							failed = 1;
							break;
						}
						seen[seen_count++] = word;
					}
				}
				if (failed) {
					break;
				}
				// The first bank already made whose colours and the tile's fit in a bank, else a new one.
				int b = -1;
				for (int i = 0; i < banks; i++) {
					if (bank_fits(bank_words + (size_t)i * (colors - 1), bank_counts[i], seen, seen_count, colors)) {
						b = i;
						break;
					}
				}
				if (b < 0) {
					if (banks >= most_banks) {
						fprintf(stderr, "satasset: %s: more than %d palettes: the tile at column %d, row %d%s has colours of "
							"none of them\n", input, most_banks, tx / side, ty / side, where);
						failed = 1;
						break;
					}
					b = banks++;
					bank_counts[b] = 0;
				}
				uint16_t *bank = bank_words + (size_t)b * (colors - 1);
				// The colours the bank lacks join it in the order they appear in the tile.
				for (int i = 0; i < seen_count; i++) {
					if (bank_index(bank, bank_counts[b], seen[i]) < 0) {
						bank[bank_counts[b]++] = seen[i];
					}
				}
				// The tile's indices: the transparent code, or 1 + the colour's place in its bank.
				for (int i = 0; i < dots; i++) {
					grid[i] = (words[i] == RGB1555_TRANS) ? TRANSPARENT_INDEX
						: (uint16_t)(bank_index(bank, bank_counts[b], words[i]) + 1);
				}
				// Equal to a tile kept already, as it is or, with flip on, once flipped horizontally, then
				// vertically, then both: that tile with those flip bits. The first match wins.
				int t = tile_find(tiles, tiles_kept, dots, grid, side, 0, 0);
				uint32_t flags = 0;
				if (t < 0 && flip) {
					t = tile_find(tiles, tiles_kept, dots, grid, side, 1, 0);
					if (t >= 0) {
						flags = PND_HFLIP;
					}
				}
				if (t < 0 && flip) {
					t = tile_find(tiles, tiles_kept, dots, grid, side, 0, 1);
					if (t >= 0) {
						flags = PND_VFLIP;
					}
				}
				if (t < 0 && flip) {
					t = tile_find(tiles, tiles_kept, dots, grid, side, 1, 1);
					if (t >= 0) {
						flags = PND_HFLIP | PND_VFLIP;
					}
				}
				if (t < 0) {
					// A new tile is kept as it is drawn, so its own flip bits are clear (flags is 0 here).
					memcpy(tiles + (size_t)tiles_kept * dots, grid, (size_t)dots * sizeof(uint16_t));
					t = tiles_kept++;
				}
				p->map[(ty / side) * p->map_w + (tx / side)] = flags |
					((uint32_t)(b * units) << PND_PALETTE_SHIFT) | (uint32_t)(t * chars);
				// A pattern name holds PND_CHAR_MAX + 1 character numbers, so a tile past them has none.
				if (tiles_kept * chars - 1 > PND_CHAR_MAX) {
					fprintf(stderr, "satasset: %s: %d tiles take more character numbers than the %d a pattern name holds\n",
						input, tiles_kept, PND_CHAR_MAX + 1);
					failed = 1;
					break;
				}
			}
		}
	}
	if (failed) {
		free(tiles);
		free(bank_words);
		free(bank_counts);
		return 1;
	}

	ts->tiles = tiles_kept;
	ts->tile_size = dots * bpp / BYTE_BITS;
	ts->data = (uint16_t *)alloc_or_die((size_t)tiles_kept * ts->tile_size, sizeof(uint16_t));
	int o = 0;
	for (int t = 0; t < tiles_kept; t++) {
		const uint16_t *kept = tiles + (size_t)t * dots;
		// A tile is its 8x8 cells upper left, upper right, lower left, lower right, each row by row, which
		// is the order the VDP2 reads its characters in (htmlsaturn vdp2.js, _pixelTile).
		for (int cy = 0; cy < side; cy += CELL_SIDE) {
			for (int cx = 0; cx < side; cx += CELL_SIDE) {
				for (int y = 0; y < CELL_SIDE; y++) {
					uint16_t row[CELL_SIDE];
					for (int x = 0; x < CELL_SIDE; x++) {
						row[x] = kept[(cy + y) * side + cx + x];
					}
					o += pack_indices(row, CELL_SIDE, bpp, ts->data + o);
				}
			}
		}
	}
	ts->palettes = banks;
	ts->palette = (uint16_t *)alloc_or_die((size_t)banks * colors, sizeof(uint16_t));
	for (int i = 0; i < banks; i++) {
		// Every bank whole: the transparent code, its colours, then the transparent code up to the bank.
		uint16_t *p = ts->palette + (size_t)i * colors;
		int n = 0;
		p[n++] = RGB1555_TRANS;
		for (int j = 0; j < bank_counts[i]; j++) {
			p[n++] = bank_words[(size_t)i * (colors - 1) + j];
		}
		while (n < colors) {
			p[n++] = RGB1555_TRANS;
		}
	}

	free(tiles);
	free(bank_words);
	free(bank_counts);
	return 0;
}

// A character starts on 20H bytes (CMDSRCA, 6.5, p. 103), so a frame's bytes are rounded up to a multiple of 20H
// and the next frame starts on one. A font's glyphs, 32 and 64 bytes, are already.
static int
char_align(int bytes)
{
	return (bytes + VDP1_CHAR_ALIGN - 1) / VDP1_CHAR_ALIGN * VDP1_CHAR_ALIGN;
}

// A frame's words: fh rows of pw. Dot x < fw of row y is the picture's at (x0, y0); the dots after it are the
// transparent code, the width being padded on the right up to VDP1_WIDTH_STEP so CMDSIZE can hold it.
static void
frame_words_fill(uint16_t *out, const uint16_t *rgb, int w, int x0, int y0, int fw, int fh, int pw)
{
	int o = 0;
	for (int y = 0; y < fh; y++) {
		for (int x = 0; x < pw; x++) {
			out[o++] = (x < fw) ? rgb[(y0 + y) * w + x0 + x] : RGB1555_TRANS;
		}
	}
}

// An indexed sprite's own numbers and its palette, instead of index_words': the frames' order is frame_words_fill's.
// Returns 0, or the first number past the bank, with *at its dot.
static int
editor_indices(int w, int h, int fw, int fh, int pw, int colors, uint16_t *indices, uint16_t *palette, int *at)
{
	int o = 0;
	for (int y0 = 0; y0 < h; y0 += fh) {
		for (int x0 = 0; x0 < w; x0 += fw) {
			for (int y = 0; y < fh; y++) {
				for (int x = 0; x < pw; x++) {
					int index = (x < fw) ? editor.indices[(y0 + y) * w + x0 + x] : TRANSPARENT_INDEX;
					if (index >= colors) {
						*at = o;
						return index;
					}
					indices[o++] = (uint16_t)index;
				}
			}
		}
	}
	memcpy(palette, editor.palette, (size_t)colors * sizeof(*palette));
	return 0;
}

// Cuts the sheet (w x h RGB1555 words, rows top to bottom) into frames of fw x fh dots, fills ss and returns
// 0; prints why to stderr and returns 1 when it cannot.
static int
sprite_sheet_build(SpriteSheet *ss, const Format *format, const uint16_t *rgb, int w, int h, int fw, int fh,
    const char *input)
{
	// A frame straddling the sheet's edge would need dots the picture does not have.
	if (w % fw != 0 || h % fh != 0) {
		fprintf(stderr, "satasset: %s: a %dx%d sheet is not a whole number of %dx%d frames\n",
			input, w, h, fw, fh);
		return 1;
	}
	// CMDSIZE holds the width divided by 8 in bits 13-8 and the height in bits 7-0 (VDP1 User's Manual,
	// character size; htmlsaturn vdp1.js, _commandCost).
	int pw = (fw + VDP1_WIDTH_STEP - 1) / VDP1_WIDTH_STEP * VDP1_WIDTH_STEP;
	if (pw > VDP1_WIDTH_MAX || fh > VDP1_HEIGHT_MAX) {
		fprintf(stderr, "satasset: %s: a %dx%d frame is larger than the VDP1's %dx%d character\n",
			input, pw, fh, VDP1_WIDTH_MAX, VDP1_HEIGHT_MAX);
		return 1;
	}

	int frames = (w / fw) * (h / fh);
	int words = pw * fh;             // the words a frame takes once padded on the right
	int frame_size = char_align(words * format->bpp / BYTE_BITS);
	int data_len;
	uint16_t *data;
	uint16_t *palette = NULL;

	if (format->bpp == RGB_BPP) {
		// The RGB mode's word is the pixel, so a frame is its words and the transparent code up to its size.
		data_len = frames * frame_size / 2;
		data = (uint16_t *)alloc_or_die((size_t)data_len, sizeof(uint16_t));
		int o = 0;
		for (int y0 = 0; y0 < h; y0 += fh) {
			for (int x0 = 0; x0 < w; x0 += fw) {
				frame_words_fill(data + o, rgb, w, x0, y0, fw, fh, pw);
				o += words;
				for (int i = words; i < frame_size / 2; i++) {
					data[o++] = RGB1555_TRANS;
				}
			}
		}
	} else {
		// 4 and 8 bits: one bank for the whole sheet, numbered over the frames in order, so two frames that
		// draw the same colour share its index.
		int count = frames * words;
		uint16_t *sheet = (uint16_t *)alloc_or_die((size_t)count, sizeof(uint16_t));
		uint16_t *indices = (uint16_t *)alloc_or_die((size_t)count, sizeof(uint16_t));
		palette = (uint16_t *)alloc_or_die((size_t)format->colors, sizeof(uint16_t));
		int o = 0;
		for (int y0 = 0; y0 < h; y0 += fh) {
			for (int x0 = 0; x0 < w; x0 += fw) {
				frame_words_fill(sheet + o, rgb, w, x0, y0, fw, fh, pw);
				o += words;
			}
		}
		int at = 0;
		int bad = editor.indices ? editor_indices(w, h, fw, fh, pw, format->colors, indices, palette, &at)
			: index_words(sheet, count, format->colors, indices, palette, &at);
		if (bad) {
			if (editor.indices) {
				fprintf(stderr, "satasset: %s: frame %d uses colour %d of its palette, and %s has %d (0 to %d): move its "
					"colours down in Aseprite, or convert it to RGB\n", input, at / words, bad, format->name,
					format->colors, format->colors - 1);
			} else {
				fprintf(stderr, "satasset: %s: more than %d colours for %s, from frame %d on (index 0 is the transparent "
					"code)\n", input, format->colors - 1, format->name, at / words);
			}
			free(sheet);
			free(indices);
			free(palette);
			return 1;
		}
		data_len = frames * frame_size;
		data = (uint16_t *)alloc_or_die((size_t)data_len, sizeof(uint16_t));
		o = 0;
		for (int f = 0; f < frames; f++) {
			int n = pack_indices(indices + f * words, words, format->bpp, data + o);
			o += n;
			// The tail bytes only align the next frame for CMDSRCA: the VDP1 reads no further than CMDSIZE.
			for (int i = n; i < frame_size; i++) {
				data[o++] = 0;
			}
		}
		free(sheet);
		free(indices);
	}

	ss->frame_w = pw;
	ss->frame_h = fh;
	ss->frames = frames;
	ss->frame_size = frame_size;
	ss->data_len = data_len;
	ss->data = data;
	ss->palette = palette;
	return 0;
}

// What every format's header starts with: the generated-file line, the include guard and <stdint.h>.
static void
print_header_start(FILE *f, const char *in_base, const char *fmt, const char *symbol_upper)
{
	fprintf(f, "/* Generated by satasset from %s (%s): the build writes it again, do not edit. */\n", in_base, fmt);
	fprintf(f, "#ifndef SATASSET_%s_H\n", symbol_upper);
	fprintf(f, "#define SATASSET_%s_H\n", symbol_upper);
	fprintf(f, "\n");
	fprintf(f, "#include <stdint.h>\n");
	if (reload_asked) {
		fprintf(f, "#include <pc_link.h>\n");
	}
	fprintf(f, "\n");
}

// What every format's C file starts with: the generated-file line and the include of its header.
static void
print_source_start(FILE *f, const char *in_base, const char *fmt, const char *h_base)
{
	fprintf(f, "/* Generated by satasset from %s (%s): the build writes it again, do not edit. */\n", in_base, fmt);
	fprintf(f, "#include \"%s\"\n", h_base);
	fprintf(f, "\n");
}

// Where a value starts on its line: VALUES_PER_LINE values a line, each line starting with a tab, values
// separated by ", ".
static void
print_value_lead(FILE *f, int i)
{
	if (i % VALUES_PER_LINE == 0) {
		if (i > 0) {
			fprintf(f, ",\n");
		}
		fprintf(f, "\t");
	} else {
		fprintf(f, ", ");
	}
}

// The body of a generated array: every line ending with ",", then the closing "};".
static void
print_values(FILE *f, const char *fmt, const uint16_t *values, int count)
{
	for (int i = 0; i < count; i++) {
		print_value_lead(f, i);
		fprintf(f, fmt, (unsigned)values[i]);
	}
	fprintf(f, ",\n");
	fprintf(f, "};\n");
}

// The same for long words (the map, a font's code points).
static void
print_longs(FILE *f, const uint32_t *values, int count)
{
	for (int i = 0; i < count; i++) {
		print_value_lead(f, i);
		fprintf(f, FMT_LONG, (unsigned long)values[i]);
	}
	fprintf(f, ",\n");
	fprintf(f, "};\n");
}

// The picture as RGB1555 words, rows top to bottom, and what an editor's file says of it besides in from; prints why
// and exits 1 when it can't be read.
static uint16_t *
rgb_load(const char *input, const char *layer, const char *level, EditorPicture *from, int *w, int *h)
{
	int ch = 0;
	unsigned char *pixels;
	if (editor_is(input)) {
		editor_picture_load(from, input, layer, level);
		pixels = from->rgba;
		*w = from->w;
		*h = from->h;
	} else {
		pixels = stbi_load(input, w, h, &ch, RGBA_CHANNELS);
	}
	if (!pixels) {
		fprintf(stderr, "satasset: %s: %s\n", input, stbi_failure_reason());
		exit(1);
	}
	// An editor's frames are one under another, as many as the sprite has.
	if (*w > MAX_SIDE || (*h > MAX_SIDE && from->frames == 0)) {
		fprintf(stderr, "satasset: %s: %dx%d is larger than %dx%d\n", input, *w, *h, MAX_SIDE, MAX_SIDE);
		exit(1);
	}
	int total = *w * *h;
	uint16_t *rgb = (uint16_t *)alloc_or_die((size_t)total, sizeof(uint16_t));
	for (int i = 0; i < total; i++) {
		rgb[i] = rgb1555_word(pixels[i * RGBA_CHANNELS + 0],
			pixels[i * RGBA_CHANNELS + 1],
			pixels[i * RGBA_CHANNELS + 2],
			pixels[i * RGBA_CHANNELS + 3]);
	}
	stbi_image_free(pixels);
	return rgb;
}

// The symbol in capitals, for the header's macros; exits 1 when it is longer than the tool takes.
static void
symbol_upper_of(const char *symbol, char *upper, size_t size)
{
	if (strlen(symbol) >= size) {
		fprintf(stderr, "satasset: symbol too long\n");
		exit(1);
	}
	strcpy(upper, symbol);
	to_upper(upper);
}

static FILE *
open_or_die(const char *path)
{
	FILE *f = fopen(path, "wb");
	if (!f) {
		die_write(path);
	}
	return f;
}

static void
close_or_die(FILE *f, const char *path)
{
	if (fclose(f) != 0) {
		die_write(path);
	}
}

// The names every writer takes: the files, the input's and header's names, the symbol in both cases.
typedef struct {
	const char *out_c;
	const char *out_h;
	const char *in_base;
	const char *h_base;
	const char *fmt;
	const char *symbol;
	const char *upper;
} Names;

// The most characters an array's length takes in the generated files, the symbol in it.
#define LENGTH_MAX (3 * SYMBOL_MAX + 64)

// An array of the generated C: its symbol's suffix (NULL for the main one), its elements' type and bytes, its length as
// the C writes it, "$" standing for the symbol in capitals, and its values, longs for the 4-byte ones.
typedef struct {
	const char *suffix;
	const char *ctype;
	int bytes;
	const char *length;
	const uint16_t *values;
	const uint32_t *longs;
	int count;
} Array;

static const char *
array_length(const Names *n, const Array *a, char *out, size_t size)
{
	size_t at = 0;
	for (const char *p = a->length; *p; p++) {
		const char *piece = (*p == '$') ? n->upper : p;
		size_t len = (*p == '$') ? strlen(n->upper) : 1;
		if (at + len >= size) {
			fprintf(stderr, "satasset: symbol too long\n");
			exit(1);
		}
		memcpy(out + at, piece, len);
		at += len;
	}
	out[at] = '\0';
	return out;
}

// The arrays of a tile set with one map, and the room for the name and the length of one more map's array (--map).
#define TILE_ARRAYS 3
#define TILE_MAP_TEXT (3 * MAP_NAME_MAX + 64)

// What every picture's and font's header and C file end with once the header's macros are written: the arrays, declared
// and defined, or, with --disc, the disc's file and where each array is in it.
static void
arrays_write(const Names *n, FILE *fh, const Array *arrays, int count)
{
	char length[LENGTH_MAX];
	const char *constness = reload_asked ? "" : "const ";
	fprintf(fh, "\n");
	if (disc_asked || reload_asked) {
		for (int i = 0; i < count; i++) {
			const Array *a = &arrays[i];
			disc_array(a->suffix, a->ctype, 0);
			for (int k = 0; k < a->count; k++) {
				disc_value(a->longs ? a->longs[k] : a->values[k], a->bytes);
			}
		}
	}
	if (disc_asked) {
		disc_declare(fh, n->symbol, n->upper);
	} else {
		for (int i = 0; i < count; i++) {
			const Array *a = &arrays[i];
			fprintf(fh, "extern %s%s %s%s%s[%s];\n", constness, a->ctype, n->symbol, a->suffix ? "_" : "",
				a->suffix ? a->suffix : "", array_length(n, a, length, sizeof(length)));
		}
	}
	if (reload_asked) {
		reload_declare(fh, n->symbol);
	}
	fprintf(fh, "\n");
	fprintf(fh, "#endif\n");
	close_or_die(fh, n->out_h);
	if (disc_asked) {
		if (disc_write(n->out_c)) {
			exit(1);
		}
		return;
	}

	FILE *fc = open_or_die(n->out_c);
	print_source_start(fc, n->in_base, n->fmt, n->h_base);
	for (int i = 0; i < count; i++) {
		const Array *a = &arrays[i];
		fprintf(fc, "%s%s%s %s%s%s[%s] __attribute__((aligned(4))) = {\n", i > 0 ? "\n" : "", constness, a->ctype, n->symbol,
			a->suffix ? "_" : "", a->suffix ? a->suffix : "", array_length(n, a, length, sizeof(length)));
		if (a->longs) {
			print_longs(fc, a->longs, a->count);
		} else {
			print_values(fc, a->bytes == 1 ? FMT_BYTE : FMT_WORD, a->values, a->count);
		}
	}
	if (reload_asked) {
		reload_define(fc, n->symbol, n->upper);
	}
	close_or_die(fc, n->out_c);
	if (reload_asked && reload_write(n->out_c)) {
		exit(1);
	}
}

// rgb555: the words are the picture, written as the VDP reads them.
static void
write_rgb555(const Names *n, const uint16_t *rgb, int w, int h)
{
	FILE *fh = open_or_die(n->out_h);
	print_header_start(fh, n->in_base, n->fmt, n->upper);
	fprintf(fh, "#define %s_WIDTH %d\n", n->upper, w);
	fprintf(fh, "#define %s_HEIGHT %d\n", n->upper, h);
	const Array picture = { NULL, "uint16_t", 2, "$_WIDTH * $_HEIGHT", rgb, NULL, w * h };
	arrays_write(n, fh, &picture, 1);
}

// pal4/pal8: the words become indices into one bank, entry 0 the transparent code, rows in order.
static int
write_pal(const Names *n, const Format *format, const uint16_t *rgb, int w, int h, const char *input)
{
	// pal4 packs two pixels a byte, so an odd width would leave half a byte; the picture cannot be written.
	if (format->bpp == PAL4_BPP && (w % PAL4_PIXELS_PER_BYTE) != 0) {
		fprintf(stderr, "satasset: %s: pal4 needs an even width (two pixels a byte)\n", input);
		return 1;
	}
	int total = w * h;
	uint16_t *palette = (uint16_t *)alloc_or_die((size_t)format->colors, sizeof(uint16_t));
	uint16_t *indices = (uint16_t *)alloc_or_die((size_t)total, sizeof(uint16_t));
	int at = 0;
	if (index_words(rgb, total, format->colors, indices, palette, &at)) {
		fprintf(stderr, "satasset: %s: more than %d colours for %s, from dot (%d, %d) on (index 0 is the transparent code)\n",
			input, format->colors - 1, n->fmt, at % w, at / w);
		free(indices);
		free(palette);
		return 1;
	}
	uint16_t *data = (uint16_t *)alloc_or_die((size_t)total, sizeof(uint16_t));
	int data_len = pack_indices(indices, total, format->bpp, data);
	free(indices);

	FILE *fh = open_or_die(n->out_h);
	print_header_start(fh, n->in_base, n->fmt, n->upper);
	fprintf(fh, "#define %s_WIDTH %d\n", n->upper, w);
	fprintf(fh, "#define %s_HEIGHT %d\n", n->upper, h);
	fprintf(fh, "#define %s_BPP %d\n", n->upper, format->bpp);
	fprintf(fh, "#define %s_COLORS %d\n", n->upper, format->colors);
	const Array arrays[] = {
		{ NULL, "uint8_t", 1, "$_WIDTH * $_HEIGHT * $_BPP / 8", data, NULL, data_len },
		{ "palette", "uint16_t", 2, "$_COLORS", palette, NULL, format->colors },
	};
	arrays_write(n, fh, arrays, 2);

	free(data);
	free(palette);
	return 0;
}

// tile4/tile8: the tiles, the map of pattern names and every bank the maps' palette numbers count; then each --map's.
static int
write_tiles(const Names *n, const Format *format, TilePicture *pictures, int count, int side, int flip)
{
	const TilePicture *own = &pictures[0];
	TileSet ts;
	memset(&ts, 0, sizeof(ts));
	if (tile_set_build(&ts, format, pictures, count, side, flip)) {
		return 1;
	}

	FILE *fh = open_or_die(n->out_h);
	print_header_start(fh, n->in_base, n->fmt, n->upper);
	fprintf(fh, "#define %s_WIDTH %d\n", n->upper, own->w);
	fprintf(fh, "#define %s_HEIGHT %d\n", n->upper, own->h);
	fprintf(fh, "#define %s_BPP %d\n", n->upper, format->bpp);
	fprintf(fh, "#define %s_COLORS %d\n", n->upper, format->colors);
	fprintf(fh, "#define %s_TILE_SIDE %d\n", n->upper, side);
	fprintf(fh, "#define %s_TILE_SIZE %d\n", n->upper, ts.tile_size);
	fprintf(fh, "#define %s_TILES %d\n", n->upper, ts.tiles);
	fprintf(fh, "#define %s_PALETTES %d\n", n->upper, ts.palettes);
	fprintf(fh, "#define %s_MAP_WIDTH %d\n", n->upper, own->map_w);
	fprintf(fh, "#define %s_MAP_HEIGHT %d\n", n->upper, own->map_h);
	// The set, its map and its palettes, then a map for each other picture. An array's name and length outlive the loop,
	// until arrays_write: both in text.
	Array *arrays = (Array *)alloc_or_die((size_t)TILE_ARRAYS + count - 1, sizeof(Array));
	char *text = (char *)alloc_or_die((size_t)count * TILE_MAP_TEXT, 1);
	arrays[0] = (Array){ NULL, "uint8_t", 1, "$_TILES * $_TILE_SIZE", ts.data, NULL, ts.tiles * ts.tile_size };
	arrays[1] = (Array){ "map", "uint32_t", 4, "$_MAP_WIDTH * $_MAP_HEIGHT", NULL, own->map, own->map_w * own->map_h };
	arrays[2] = (Array){ "palette", "uint16_t", 2, "$_PALETTES * $_COLORS", ts.palette, NULL,
		ts.palettes * format->colors };
	for (int i = 1; i < count; i++) {
		const TilePicture *p = &pictures[i];
		char *suffix = text + (size_t)i * TILE_MAP_TEXT;
		char *length = suffix + MAP_NAME_MAX + sizeof("_map");
		fprintf(fh, "#define %s_%s_WIDTH %d\n", n->upper, p->upper, p->w);
		fprintf(fh, "#define %s_%s_HEIGHT %d\n", n->upper, p->upper, p->h);
		fprintf(fh, "#define %s_%s_MAP_WIDTH %d\n", n->upper, p->upper, p->map_w);
		fprintf(fh, "#define %s_%s_MAP_HEIGHT %d\n", n->upper, p->upper, p->map_h);
		snprintf(suffix, MAP_NAME_MAX + sizeof("_map"), "%s_map", p->name);
		snprintf(length, TILE_MAP_TEXT - MAP_NAME_MAX - sizeof("_map"), "$_%s_MAP_WIDTH * $_%s_MAP_HEIGHT", p->upper,
			p->upper);
		arrays[TILE_ARRAYS + i - 1] = (Array){ suffix, "uint32_t", 4, length, NULL, p->map, p->map_w * p->map_h };
	}
	arrays_write(n, fh, arrays, TILE_ARRAYS + count - 1);

	free(arrays);
	free(text);
	free(ts.data);
	free(ts.palette);
	return 0;
}

// sprite4/sprite8/sprite16: the frames one after another, each frame_size bytes, and the bank (4 and 8 bits).
static int
write_sprites(const Names *n, const Format *format, const uint16_t *rgb, int w, int h, int fw, int fh_dots,
    const char *input)
{
	SpriteSheet ss;
	memset(&ss, 0, sizeof(ss));
	if (sprite_sheet_build(&ss, format, rgb, w, h, fw, fh_dots, input)) {
		return 1;
	}
	int rgb_mode = (format->bpp == RGB_BPP);

	FILE *fh = open_or_die(n->out_h);
	print_header_start(fh, n->in_base, n->fmt, n->upper);
	fprintf(fh, "#define %s_FRAME_WIDTH %d\n", n->upper, ss.frame_w);
	fprintf(fh, "#define %s_FRAME_HEIGHT %d\n", n->upper, ss.frame_h);
	fprintf(fh, "#define %s_FRAMES %d\n", n->upper, ss.frames);
	fprintf(fh, "#define %s_FRAME_SIZE %d\n", n->upper, ss.frame_size);
	fprintf(fh, "#define %s_BPP %d\n", n->upper, format->bpp);
	if (!rgb_mode) {
		fprintf(fh, "#define %s_COLORS %d\n", n->upper, format->colors);
	}
	if (rgb_mode) {
		const Array frames = { NULL, "uint16_t", 2, "$_FRAMES * $_FRAME_SIZE / 2", ss.data, NULL, ss.data_len };
		arrays_write(n, fh, &frames, 1);
	} else {
		const Array arrays[] = {
			{ NULL, "uint8_t", 1, "$_FRAMES * $_FRAME_SIZE", ss.data, NULL, ss.data_len },
			{ "palette", "uint16_t", 2, "$_COLORS", ss.palette, NULL, format->colors },
		};
		arrays_write(n, fh, arrays, 2);
	}

	free(ss.data);
	free(ss.palette);
	return 0;
}

// A font's glyphs are cut as sprite4 cuts a sheet (#129), under the font's name so a refusal names it.
static const Format FONT_CUT = { FONT_FORMAT, KIND_SPRITE, PAL4_BPP, PAL4_COLORS };

// An entry of a font's table: a character and its glyph.
typedef struct {
	uint32_t point;
	uint16_t glyph;
} FontChar;

static int
font_char_compare(const void *a, const void *b)
{
	uint32_t pa = ((const FontChar *)a)->point;
	uint32_t pb = ((const FontChar *)b)->point;
	return (pa > pb) - (pa < pb);
}

// The dot at (x, y) of a 4-bit glyph, rows of glyph_w dots, the left dot in the high nibble.
static int
font_dot(const uint16_t *glyph, int glyph_w, int x, int y)
{
	uint16_t byte = glyph[(y * glyph_w + x) / PAL4_PIXELS_PER_BYTE];
	return (x % PAL4_PIXELS_PER_BYTE) ? (byte & NIBBLE_MASK) : (byte >> NIBBLE_BITS);
}

// A sheet glyph's width: its columns from the left edge to the rightmost dot that isn't the transparent code. A
// glyph with no dot (a space) gives nothing to measure, so it keeps the whole glyph's width, the room its
// author drew (docs/decisions.md, #38); and so does a full-width character, whose place in its cell is part of it: a
// full stop's dots reach a quarter of the way (#696).
static int
font_width(const uint16_t *glyph, int glyph_w, int glyph_h, uint32_t point)
{
	if (chars_full_width(point)) {
		return glyph_w;
	}
	int width = 0;
	for (int y = 0; y < glyph_h; y++) {
		for (int x = width; x < glyph_w; x++) {
			if (font_dot(glyph, glyph_w, x, y) != TRANSPARENT_INDEX) {
				width = x + 1;
			}
		}
	}
	return width ? width : glyph_w;
}

// What a font is once its glyphs are bytes, from a sheet or a font file: glyphs of frame_size bytes in data, one
// byte a value, glyph i the character at place i of the characters file.
typedef struct {
	int glyphs;
	int glyph_w;
	int glyph_h;
	int frame_size;
	const uint16_t *data;
	const uint16_t *palette;    // PAL4_COLORS words
	const uint16_t *width_of;   // each glyph's advance, or NULL
	const FontFile *file;       // the font file's baseline and origin, or NULL for a sheet
} FontOut;

// The glyphs of the cache the font is drawn from (--cache), 0 when it is loaded whole.
static int font_cache;

// The limits every font meets, whatever it was made from, each refusal naming the glyph past it; then the
// header and the C file: the glyphs, the bank, the table from code point to glyph ascending (for a binary
// search) and, with widths, each glyph's.
static int
font_emit(const Names *n, const FontOut *o, const char *chars_path, const Chars *chars, const char *input)
{
	if (o->glyphs > FONT_GLYPHS_MAX) {
		fprintf(stderr, "satasset: %s: %d characters, more than the %d glyphs text.h numbers\n", chars_path,
			o->glyphs, FONT_GLYPHS_MAX);
		return 1;
	}
	// Only a glyph 8 dots wide and whole cells high is VDP2 cells too.
	if (!font_cache && o->glyph_w == CELL_SIDE && o->glyph_h % CELL_SIDE == 0 &&
	    o->glyphs * (o->glyph_h / CELL_SIDE) > FONT_CELLS_MAX) {
		fprintf(stderr, "satasset: %s: %d glyphs of %dx%d are more than the %d VDP2 characters a pattern name numbers\n",
			input, o->glyphs, o->glyph_w, o->glyph_h, FONT_CELLS_MAX);
		return 1;
	}
	if (font_cache && (long)font_cache * o->frame_size > FONT_VRAM_MAX) {
		fprintf(stderr, "satasset: %s: a cache of %d glyphs of %d bytes is past VDP1 VRAM's %d bytes for a font\n", input,
			font_cache, o->frame_size, FONT_VRAM_MAX);
		return 1;
	}
	if (!font_cache && (long)o->glyphs * o->frame_size > FONT_VRAM_MAX) {
		int g = FONT_VRAM_MAX / o->frame_size;
		fprintf(stderr, "satasset: %s: glyph %d, U+%04X (%s:%d:%d), and the %d after it don't fit in VDP1 VRAM: "
			"%d glyphs of %d bytes are past its %d bytes for a font\n", input, g + 1, (unsigned)chars->points[g],
			chars_path, chars->lines[g], chars->columns[g], o->glyphs - g - 1, o->glyphs, o->frame_size,
			FONT_VRAM_MAX);
		return 1;
	}

	int glyphs = o->glyphs;
	FontChar *table = (FontChar *)alloc_or_die((size_t)glyphs, sizeof(FontChar));
	for (int i = 0; i < glyphs; i++) {
		table[i].point = chars->points[i];
		table[i].glyph = (uint16_t)i;
	}
	// chars_read refused a character twice, so the order is total.
	qsort(table, (size_t)glyphs, sizeof(FontChar), font_char_compare);
	uint32_t *points = (uint32_t *)alloc_or_die((size_t)glyphs, sizeof(uint32_t));
	uint16_t *glyph_of = (uint16_t *)alloc_or_die((size_t)glyphs, sizeof(uint16_t));
	for (int i = 0; i < glyphs; i++) {
		points[i] = table[i].point;
		glyph_of[i] = table[i].glyph;
	}

	FILE *fh = open_or_die(n->out_h);
	print_header_start(fh, n->in_base, n->fmt, n->upper);
	fprintf(fh, "#define %s_GLYPH_WIDTH %d\n", n->upper, o->glyph_w);
	fprintf(fh, "#define %s_GLYPH_HEIGHT %d\n", n->upper, o->glyph_h);
	fprintf(fh, "#define %s_GLYPHS %d\n", n->upper, glyphs);
	fprintf(fh, "#define %s_GLYPH_SIZE %d\n", n->upper, o->frame_size);
	fprintf(fh, "#define %s_BPP %d\n", n->upper, FONT_CUT.bpp);
	fprintf(fh, "#define %s_COLORS %d\n", n->upper, FONT_CUT.colors);
	if (font_cache) {
		fprintf(fh, "#define %s_CACHE_GLYPHS %d\n", n->upper, font_cache);
	}
	if (o->file) {
		// A font file's glyphs sit on a shared baseline, its first row under the baseline, with the pen at column
		// ORIGIN_X of the glyph (fontfile.c).
		fprintf(fh, "#define %s_BASELINE %d\n", n->upper, o->file->baseline);
		fprintf(fh, "#define %s_ORIGIN_X %d\n", n->upper, o->file->origin_x);
	}
	const Array arrays[] = {
		{ NULL, "uint8_t", 1, "$_GLYPHS * $_GLYPH_SIZE", o->data, NULL, glyphs * o->frame_size },
		{ "palette", "uint16_t", 2, "$_COLORS", o->palette, NULL, FONT_CUT.colors },
		{ "chars", "uint32_t", 4, "$_GLYPHS", NULL, points, glyphs },
		{ "char_glyphs", "uint16_t", 2, "$_GLYPHS", glyph_of, NULL, glyphs },
		{ "widths", "uint8_t", 1, "$_GLYPHS", o->width_of, NULL, glyphs },
	};
	arrays_write(n, fh, arrays, o->width_of ? 5 : 4);

	free(table);
	free(points);
	free(glyph_of);
	return 0;
}

// Keeps of a sheet's glyphs those whose character is in the file at only_path (--only, #696), in the sheet's order:
// chars, data and width_of (or NULL) close up. Returns how many stay, or 0 once it has said what is wrong: a file it
// can't read, or a character of it the sheet doesn't have.
static int
font_only(Chars *chars, const char *chars_path, const char *only_path, uint16_t *data, int frame_size,
    uint16_t *width_of)
{
	Chars only;
	int kept = 0;
	if (chars_read(only_path, &only)) {
		return 0;
	}
	for (int i = 0; i < only.count; i++) {
		if (chars_find(chars, only.points[i]) < 0) {
			fprintf(stderr, "satasset: %s:%d:%d: U+%04X is not in %s\n", only_path, only.lines[i], only.columns[i],
				(unsigned)only.points[i], chars_path);
			chars_free(&only);
			return 0;
		}
	}
	for (int g = 0; g < chars->count; g++) {
		if (chars_find(&only, chars->points[g]) < 0) {
			continue;
		}
		chars->points[kept] = chars->points[g];
		chars->lines[kept] = chars->lines[g];
		chars->columns[kept] = chars->columns[g];
		memmove(data + (size_t)kept * frame_size, data + (size_t)g * frame_size, (size_t)frame_size * sizeof(*data));
		if (width_of) {
			width_of[kept] = width_of[g];
		}
		kept++;
	}
	chars->count = kept;
	chars_free(&only);
	return kept;
}

// font from a sheet: its glyphs, left to right, top to bottom, as sprite4 cuts them (one bank for the whole
// font), the first chars->count of them; with widths, each glyph's width (font_width).
static int
write_font(const Names *n, const char *chars_path, Chars *chars, const char *only_path, const uint16_t *rgb, int w,
    int h, int glyph_w, int glyph_h, int widths, const char *input)
{
	SpriteSheet ss;
	memset(&ss, 0, sizeof(ss));
	if (sprite_sheet_build(&ss, &FONT_CUT, rgb, w, h, glyph_w, glyph_h, input)) {
		return 1;
	}
	int glyphs = chars->count;
	int failed = 1;
	uint16_t *width_of = NULL;

	if (glyphs > ss.frames) {
		fprintf(stderr, "satasset: %s: %d characters for a sheet of %d glyphs (%s)\n", chars_path, glyphs,
			ss.frames, input);
		goto done;
	}
	// A glyph after the last character is drawn by none: a dot there means the characters file and the sheet
	// have come apart (a character left out), so the font is refused rather than written shifted.
	for (int g = glyphs; g < ss.frames; g++) {
		for (int i = 0; i < ss.frame_size; i++) {
			if (ss.data[g * ss.frame_size + i] != 0) {
				int across = w / glyph_w;
				fprintf(stderr, "satasset: %s: glyph %d (row %d, column %d of the sheet) has dots, but %s names %d characters\n",
					input, g + 1, g / across + 1, g % across + 1, chars_path, glyphs);
				goto done;
			}
		}
	}
	if (widths) {
		width_of = (uint16_t *)alloc_or_die((size_t)glyphs, sizeof(uint16_t));
		for (int g = 0; g < glyphs; g++) {
			width_of[g] = (uint16_t)font_width(ss.data + g * ss.frame_size, glyph_w, glyph_h, chars->points[g]);
		}
	}
	if (only_path) {
		glyphs = font_only(chars, chars_path, only_path, ss.data, ss.frame_size, width_of);
		if (glyphs == 0) {
			goto done;
		}
	}
	FontOut out = { glyphs, glyph_w, glyph_h, ss.frame_size, ss.data, ss.palette, width_of, NULL };
	failed = font_emit(n, &out, chars_path, chars, input);

done:
	free(width_of);
	free(ss.data);
	free(ss.palette);
	return failed;
}

// font from a BDF or TrueType/OpenType file (#695): fontfile.c places each character's glyph in its cell as
// palette indices, packed here as sprite4 packs a frame; with widths, each glyph's advance as the file gives it.
static int
write_font_file(const Names *n, const char *chars_path, const Chars *chars, const FontFile *file, int widths,
    const char *input)
{
	int words = file->cell_w * file->cell_h;
	int frame_size = char_align(words * PAL4_BPP / BYTE_BITS);
	uint16_t *indices = (uint16_t *)alloc_or_die((size_t)words, sizeof(uint16_t));
	uint16_t *data = (uint16_t *)alloc_or_die((size_t)file->count * (size_t)frame_size, sizeof(uint16_t));
	uint16_t *width_of = NULL;
	for (int g = 0; g < file->count; g++) {
		for (int i = 0; i < words; i++) {
			indices[i] = file->dots[(size_t)g * (size_t)words + (size_t)i];
		}
		// The tail bytes only align the next glyph for CMDSRCA, as a sprite sheet's (sprite_sheet_build).
		pack_indices(indices, words, PAL4_BPP, data + (size_t)g * (size_t)frame_size);
	}
	if (widths) {
		width_of = (uint16_t *)alloc_or_die((size_t)file->count, sizeof(uint16_t));
		for (int g = 0; g < file->count; g++) {
			width_of[g] = (uint16_t)file->advance[g];
		}
	}
	FontOut out = { file->count, file->cell_w, file->cell_h, frame_size, data, file->palette, width_of, file };
	int failed = font_emit(n, &out, chars_path, chars, input);
	free(indices);
	free(data);
	free(width_of);
	return failed;
}

// --glyph's "<w>x<h>": w a multiple of FONT_GLYPH_STEP up to FONT_GLYPH_WIDTH_MAX, h up to FONT_GLYPH_HEIGHT_MAX;
// anything else is a usage error.
static void
font_glyph_parse(const char *v, int *glyph_w, int *glyph_h)
{
	const char *x = strchr(v, 'x');
	char wtext[FONT_GLYPH_ARG_MAX];
	int w = -1;
	int h = -1;
	if (x && (size_t)(x - v) < sizeof(wtext)) {
		memcpy(wtext, v, (size_t)(x - v));
		wtext[x - v] = '\0';
		w = parse_count(wtext);
		h = parse_count(x + 1);
	}
	if (w < FONT_GLYPH_STEP || w > FONT_GLYPH_WIDTH_MAX || w % FONT_GLYPH_STEP != 0 || h < 1 ||
	    h > FONT_GLYPH_HEIGHT_MAX) {
		fprintf(stderr, "satasset: --glyph is <w>x<h>: w a multiple of %d up to %d (a VDP1 character's width that "
			"text.h holds), h 1 to %d\n", FONT_GLYPH_STEP, FONT_GLYPH_WIDTH_MAX, FONT_GLYPH_HEIGHT_MAX);
		exit(2);
	}
	*glyph_w = w;
	*glyph_h = h;
}

// satasset font <sheet.png|font.bdf|font.ttf|font.otf> <chars.txt> <output.c> <output.h> <symbol> [--glyph WxH]
// [--widths] [--only <chars.txt>] [--cache <glyphs>] [--encoding <name>] [--size <dots>] [--levels 2|16]
// [--threshold <1-255>] (#38, #695, #696).
static int
font_main(int argc, char **argv)
{
	if (argc < FONT_ARGS) {
		die_usage();
	}
	const char *input = argv[2];
	const char *chars_path = argv[3];
	const char *symbol = argv[6];
	if (symbol_refused(symbol)) {
		exit(2);
	}
	int bdf = fontfile_is_bdf(input);
	int outline = fontfile_is_outline(input);

	int glyph_w = 0;
	int glyph_h = 0;
	int widths = 0;
	FontFileOptions options = { 0, 0, 0, FONTFILE_LEVELS_4BIT, FONTFILE_THRESHOLD_DEFAULT };
	int threshold_given = 0;
	const char *only_path = NULL;
	for (int i = FONT_ARGS; i < argc; i++) {
		if (strcmp(argv[i], "--glyph") == 0 && i + 1 < argc) {
			font_glyph_parse(argv[++i], &glyph_w, &glyph_h);
		} else if (strcmp(argv[i], "--widths") == 0) {
			widths = 1;
		} else if (strcmp(argv[i], "--only") == 0 && !bdf && !outline && i + 1 < argc) {
			only_path = argv[++i];
		} else if (strcmp(argv[i], "--cache") == 0 && i + 1 < argc) {
			font_cache = parse_count(argv[++i]);
			if (font_cache < 1) {
				fprintf(stderr, "satasset: --cache is a number of glyphs, 1 to %d\n", MAX_SIDE);
				exit(2);
			}
		} else if (strcmp(argv[i], "--encoding") == 0 && i + 1 < argc) {
			if (chars_encoding_set(argv[++i])) {
				fprintf(stderr, "satasset: --encoding is utf-8 or shift_jis\n");
				exit(2);
			}
		} else if (strcmp(argv[i], "--size") == 0 && outline && i + 1 < argc) {
			options.size = parse_count(argv[++i]);
			if (options.size < 1 || options.size > FONT_GLYPH_HEIGHT_MAX) {
				fprintf(stderr, "satasset: --size is 1 to %d dots to the em\n", FONT_GLYPH_HEIGHT_MAX);
				exit(2);
			}
		} else if (strcmp(argv[i], "--levels") == 0 && outline && i + 1 < argc) {
			options.levels = parse_count(argv[++i]);
			if (options.levels != FONTFILE_LEVELS_1BIT && options.levels != FONTFILE_LEVELS_4BIT) {
				fprintf(stderr, "satasset: --levels is %d (1 bit) or %d (4 bits)\n", FONTFILE_LEVELS_1BIT,
					FONTFILE_LEVELS_4BIT);
				exit(2);
			}
		} else if (strcmp(argv[i], "--threshold") == 0 && outline && i + 1 < argc) {
			options.threshold = parse_count(argv[++i]);
			threshold_given = 1;
			if (options.threshold < 1 || options.threshold > FONTFILE_COVERAGE_FULL) {
				fprintf(stderr, "satasset: --threshold is 1 to %d\n", FONTFILE_COVERAGE_FULL);
				exit(2);
			}
		} else {
			fprintf(stderr, "satasset: '%s' is not an option of %s from %s\n", argv[i], FONT_FORMAT,
				bdf ? "a BDF font" : outline ? "an outline font" : "a sheet");
			die_usage();
		}
	}
	if (outline && options.size == 0) {
		fprintf(stderr, "satasset: an outline font needs --size <dots to the em>\n");
		exit(2);
	}
	if (threshold_given && options.levels != FONTFILE_LEVELS_1BIT) {
		fprintf(stderr, "satasset: --threshold is for --levels %d\n", FONTFILE_LEVELS_1BIT);
		exit(2);
	}

	Chars chars;
	if (chars_read(chars_path, &chars)) {
		return 1;
	}
	char symbol_upper[SYMBOL_MAX];
	symbol_upper_of(symbol, symbol_upper, sizeof(symbol_upper));

	// The generated files name both sources.
	const char *source_base = basename_of(input);
	const char *chars_base = basename_of(chars_path);
	size_t from_len = strlen(source_base) + strlen(chars_base) + sizeof(" and ");
	char *from = (char *)alloc_or_die(from_len, 1);
	snprintf(from, from_len, "%s and %s", source_base, chars_base);
	Names names = { argv[4], argv[5], from, basename_of(argv[5]), FONT_FORMAT, symbol, symbol_upper };

	int failed;
	if (bdf || outline) {
		options.cell_w = glyph_w;
		options.cell_h = glyph_h;
		FontFile file;
		failed = fontfile_read(input, chars_path, &chars, &options, &file);
		if (!failed) {
			failed = write_font_file(&names, chars_path, &chars, &file, widths, input);
		}
		fontfile_free(&file);
	} else {
		int w = 0;
		int h = 0;
		uint16_t *rgb = rgb_load(input, NULL, NULL, &editor, &w, &h);
		failed = write_font(&names, chars_path, &chars, only_path, rgb, w, h, glyph_w ? glyph_w : FONT_GLYPH_WIDTH_DEFAULT,
			glyph_h ? glyph_h : FONT_GLYPH_HEIGHT_DEFAULT, widths, input);
		free(rgb);
	}
	free(from);
	chars_free(&chars);
	return failed;
}

// What goes between two pictures' names in the generated files.
#define FROM_AND " and "

// A --map's name, which goes in the middle of the header's: letters, digits and '_', not the one that makes the
// asset's own names, nor another map's, in capitals. Fills its capitals; anything else is a usage error.
static void
map_name_check(const TilePicture *pictures, TilePicture *p)
{
	int bad = (strlen(p->name) >= MAP_NAME_MAX) || (p->name[0] == '\0');
	for (const char *c = p->name; *c && !bad; c++) {
		bad = !((*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9') || *c == '_');
	}
	if (bad) {
		fprintf(stderr, "satasset: --map %s: a map's name is letters, digits and '_', %d at most\n", p->name,
			MAP_NAME_MAX - 1);
		exit(2);
	}
	symbol_upper_of(p->name, p->upper, sizeof(p->upper));
	bad = strcmp(p->upper, "MAP") == 0;
	for (const TilePicture *other = pictures + 1; other < p; other++) {
		bad |= strcmp(p->upper, other->upper) == 0;
	}
	if (bad) {
		fprintf(stderr, "satasset: --map %s: the header has that name already\n", p->name);
		exit(2);
	}
}

// The formats arrays_write() writes.
static int
reload_takes(const char *fmt)
{
	for (size_t i = 0; i < sizeof(FORMATS) / sizeof(FORMATS[0]); i++) {
		if (strcmp(fmt, FORMATS[i].name) == 0) {
			return 1;
		}
	}
	return strcmp(fmt, FONT_FORMAT) == 0;
}

static int
convert(int argc, char **argv)
{
	if (argc < 6) {
		die_usage();
	}

	const char *fmt = argv[1];
	// The strings and the editors' objects, grid and animation are tables with pointers, few bytes, and a QOA is already
	// a file (saturn_qoa_file).
	if (disc_asked && (strcmp(fmt, PO_FORMAT) == 0 || strcmp(fmt, QOA_FORMAT) == 0 ||
			strcmp(fmt, PCM_STREAM_FORMAT) == 0 || strcmp(fmt, EDITOR_OBJECTS) == 0
			|| strcmp(fmt, EDITOR_GRID) == 0 || strcmp(fmt, EDITOR_ANIMATION) == 0)) {
		fprintf(stderr, "satasset: --disc doesn't take %s\n", fmt);
		exit(2);
	}
	// Pictures and fonts: their arrays are all the asset. A mesh's bounds and a sound's rate are constants of the program
	// besides, and the program's own copies of a sound are in sound RAM: those go as a file for the disc.
	if (reload_asked && !reload_takes(fmt)) {
		fprintf(stderr, "satasset: --reload is for pictures and fonts, not %s\n", fmt);
		exit(2);
	}
	const char *input = argv[2];
	const char *symbol = argv[5];

	// A map's objects, its collision and a sprite's tags are tables: editor_out.c writes them (#691).
	if (strcmp(fmt, EDITOR_OBJECTS) == 0 || strcmp(fmt, EDITOR_GRID) == 0 || strcmp(fmt, EDITOR_ANIMATION) == 0) {
		return editor_main(argc, argv);
	}

	// A font is a picture and its characters file, one argument more than the others (#38).
	if (strcmp(fmt, FONT_FORMAT) == 0) {
		return font_main(argc, argv);
	}

	// Strings are not a picture: po.c reads the PO files and the font's characters (#38).
	if (strcmp(fmt, PO_FORMAT) == 0) {
		return po_main(argc, argv);
	}

	// A glTF's skin as a mesh of bones (#1173).
	if (strcmp(fmt, BONES_FORMAT) == 0) {
		return bones_main(argc, argv);
	}

	// A model is not a picture: model.c reads and writes it, with the same arguments (#85).
	if (strcmp(fmt, MODEL_FORMAT) == 0) {
		return model_main(argc, argv);
	}

	// A sound is not a picture: pcm.c reads the WAV and writes it, with the same arguments (#84).
	if (strcmp(fmt, PCM_FORMAT) == 0) {
		return pcm_main(argc, argv);
	}
	if (strcmp(fmt, QOA_FORMAT) == 0) {
		return qoa_main(argc, argv);
	}
	if (strcmp(fmt, PCM_STREAM_FORMAT) == 0) {
		return pcm_stream_main(argc, argv);
	}

	// A song is a .mid and its .sf2: song.c reads both and the driver's image, and writes the song image (#107).
	if (strcmp(fmt, SONG_FORMAT) == 0) {
		return song_main(argc, argv);
	}

	const Format *format = NULL;
	for (size_t i = 0; i < sizeof(FORMATS) / sizeof(FORMATS[0]); i++) {
		if (strcmp(fmt, FORMATS[i].name) == 0) {
			format = &FORMATS[i];
			break;
		}
	}
	if (!format) {
		fprintf(stderr, "satasset: unknown format '%s'\n", fmt);
		exit(2);
	}

	if (symbol_refused(symbol)) {
		exit(2);
	}

	// The options, each only for the formats it applies to.
	int side = CELL_SIDE;
	int flip = 1;
	int frame_w = 0;
	int frame_h = 0;
	int pages_w = 0;
	int pages_h = 0;
	const char *depfile = NULL;
	// The asset's own picture and one for each --map (#1077).
	TilePicture *pictures = (TilePicture *)alloc_or_die((size_t)argc, sizeof(TilePicture));
	TilePicture *last = pictures;
	int editors = editor_is(input);
	last->input = input;
	for (int i = 6; i < argc; i++) {
		if (strcmp(argv[i], "--cell") == 0 && format->kind == KIND_TILE && i + 1 < argc) {
			side = parse_count(argv[++i]);
			if (side != CELL_SIDE && side != TILE_SIDE_2X2) {
				fprintf(stderr, "satasset: --cell is %d or %d\n", CELL_SIDE, TILE_SIDE_2X2);
				exit(2);
			}
		} else if (strcmp(argv[i], "--no-flip") == 0 && format->kind == KIND_TILE) {
			flip = 0;
		} else if (strcmp(argv[i], "--frame") == 0 && format->kind == KIND_SPRITE && i + 1 < argc) {
			if (parse_size(argv[++i], &frame_w, &frame_h)) {
				fprintf(stderr, "satasset: --frame is <width>x<height>\n");
				exit(2);
			}
		} else if (strcmp(argv[i], "--plane") == 0 && format->kind == KIND_TILE && i + 1 < argc) {
			// The plane sizes PLSZ has: 1x1, 2x1 and 2x2 pages (ST-058-R2 4.7, Plane Size Register).
			if (parse_size(argv[++i], &pages_w, &pages_h) || pages_w > PLANE_PAGES || pages_h > pages_w) {
				fprintf(stderr, "satasset: --plane is 1x1, 2x1 or 2x2\n");
				exit(2);
			}
		} else if (strcmp(argv[i], "--map") == 0 && format->kind == KIND_TILE && i + 2 < argc) {
			last++;
			last->name = argv[i + 1];
			last->input = argv[i + 2];
			editors |= editor_is(last->input);
			i += 2;
			map_name_check(pictures, last);
		} else if (strcmp(argv[i], "--layer") == 0 && editor_is(last->input) && i + 1 < argc) {
			last->layer = argv[++i];
		} else if (strcmp(argv[i], "--level") == 0 && editor_is(last->input) && i + 1 < argc) {
			last->level = argv[++i];
		} else if (strcmp(argv[i], "--depfile") == 0 && editors && i + 1 < argc) {
			depfile = argv[++i];
		} else {
			fprintf(stderr, "satasset: '%s' is not an option of %s\n", argv[i], fmt);
			die_usage();
		}
	}

	int w = 0;
	int h = 0;
	uint16_t *rgb = rgb_load(input, pictures->layer, pictures->level, &editor, &w, &h);
	pictures->rgb = rgb;
	pictures->w = w;
	pictures->h = h;
	pictures->editor = editor;
	for (TilePicture *p = pictures + 1; p <= last; p++) {
		p->rgb = rgb_load(p->input, p->layer, p->level, &p->editor, &p->w, &p->h);
	}
	if (depfile) {
		editor_deps_write(depfile, argv[3]);
	}
	if (editor.frames > 0 && frame_w == 0) {
		frame_w = editor.frame_w;
		frame_h = editor.frame_h;
	}
	// A page is 512 dots a side with either tile: 64x64 cells of 8 or 32x32 of 16.
	for (const TilePicture *p = pictures; p <= last; p++) {
		if (pages_w > 0 && (p->w > pages_w * PAGE_DOTS || p->h > pages_h * PAGE_DOTS)) {
			fprintf(stderr, "satasset: %s: a %dx%d-dot map is larger than a plane of %dx%d pages, %dx%d dots: the tiles "
				"from column %d, row %d on are outside it\n", p->input, p->w, p->h, pages_w, pages_h,
				pages_w * PAGE_DOTS, pages_h * PAGE_DOTS, (p->w > pages_w * PAGE_DOTS) ? pages_w * PAGE_DOTS / side : 0,
				(p->h > pages_h * PAGE_DOTS) ? pages_h * PAGE_DOTS / side : 0);
			exit(1);
		}
	}

	char symbol_upper[SYMBOL_MAX];
	symbol_upper_of(symbol, symbol_upper, sizeof(symbol_upper));

	// The generated files name every picture.
	size_t from_len = 1;
	for (const TilePicture *p = pictures; p <= last; p++) {
		from_len += strlen(basename_of(p->input)) + strlen(FROM_AND);
	}
	char *from = (char *)alloc_or_die(from_len, 1);
	for (const TilePicture *p = pictures; p <= last; p++) {
		strcat(from, (p > pictures) ? FROM_AND : "");
		strcat(from, basename_of(p->input));
	}
	Names names = { argv[3], argv[4], from, basename_of(argv[4]), fmt, symbol, symbol_upper };
	int failed = 0;
	switch (format->kind) {
	case KIND_RGB:
		write_rgb555(&names, rgb, w, h);
		break;
	case KIND_PAL:
		failed = write_pal(&names, format, rgb, w, h, input);
		break;
	case KIND_TILE:
		failed = write_tiles(&names, format, pictures, (int)(last - pictures) + 1, side, flip);
		break;
	case KIND_SPRITE:
		// With no --frame the whole sheet is one frame.
		failed = write_sprites(&names, format, rgb, w, h, frame_w ? frame_w : w, frame_h ? frame_h : h, input);
		break;
	}

	for (TilePicture *p = pictures; p <= last; p++) {
		free(p->rgb);
		free(p->map);
	}
	free(pictures);
	free(from);
	return failed;
}

int
main(int argc, char **argv)
{
	// The characters a game's strings use, as a characters file (#696): no symbol, so it is before the count below.
	if (argc > 1 && strcmp(argv[1], CHARACTERS_COMMAND) == 0) {
		return characters_main(argc, argv);
	}
	// --disc (#913) or --reload (#28) before the format: the rest of the line is the format's own, as without it.
	if (argc > 1 && (strcmp(argv[1], "--disc") == 0 || strcmp(argv[1], "--reload") == 0)) {
		disc_asked = strcmp(argv[1], "--disc") == 0;
		reload_asked = !disc_asked;
		argc--;
		argv++;
	}
	int failed = convert(argc, argv);
	if (failed || !(disc_asked || reload_asked)) {
		return failed;
	}
	// A font has one argument more, its characters file.
	int font = strcmp(argv[1], FONT_FORMAT) == 0;
	char upper[SYMBOL_MAX];
	symbol_upper_of(argv[font ? 6 : 5], upper, sizeof(upper));
	return layout_write(argv[font ? 5 : 4], upper);
}
