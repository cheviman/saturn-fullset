/**
 *    Name:         aseprite.c
 *    Description:  Aseprite's sprites (.ase, .aseprite) for satasset (#691): the frames as Aseprite draws them, one
 *                  under another, the palette of an indexed one, and the tags with each frame's milliseconds. Written
 *                  from "Aseprite File Format (.ase/.aseprite) Specifications", docs/ase-file-specs.md of Aseprite's
 *                  repository.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "editor.h"
#include "pixel.h"
#include "stb_image.h"

#define HEADER_SIZE 128
#define HEADER_MAGIC 0xA5E0
#define HEADER_LAYER_OPACITY 1       // the flag: a layer's opacity is meant
#define FRAME_HEADER_SIZE 16
#define FRAME_MAGIC 0xF1FA
#define CHUNK_HEADER_SIZE 6

#define CHUNK_PALETTE_OLD 0x0004     // 0 to 255 a channel
#define CHUNK_PALETTE_OLDER 0x0011   // 0 to 63 a channel
#define CHUNK_LAYER 0x2004
#define CHUNK_CEL 0x2005
#define CHUNK_TAGS 0x2018
#define CHUNK_PALETTE 0x2019

#define LAYER_VISIBLE 1
#define LAYER_BACKGROUND 8
#define LAYER_REFERENCE 64
#define LAYER_NORMAL 0
#define LAYER_GROUP 1
#define BLEND_NORMAL 0

#define CEL_RAW 0
#define CEL_LINKED 1
#define CEL_ZLIB 2

#define DEPTH_RGBA 32
#define DEPTH_GRAY 16
#define DEPTH_INDEXED 8

#define OPAQUE 255
// The canvas and the frames of any sprite the VDP1 draws, with room to spare: the format's own limit is 65535 of each.
#define SIDE_MAX 4096
#define DOTS_MAX (1L << 28)

typedef struct {
	char *name;
	int visible;         // it and its groups
	int background;
	int group;
	int type;
	int blend;
	int opacity;
} AseLayer;

typedef struct {
	int frame;
	int layer;
	int x;
	int y;
	int opacity;
	int type;
	int z;
	int w;
	int h;
	int linked;          // CEL_LINKED: the frame whose cel of this layer it is
	unsigned char *dots;
} AseCel;

typedef unsigned char AsePalette[EDITOR_COLORS_MAX][RGBA_CHANNELS];

typedef struct {
	const char *path;
	const unsigned char *data;
	size_t size;
	int frames;
	int w;
	int h;
	int depth;
	int layer_opacity;
	int transparent;
	int *durations;
	AseLayer *layers;
	int layer_count;
	AseCel *cels;
	int cel_count;
	AsePalette *palettes; // each frame's
	int palette_changes;  // a frame after the first has another
	EditorTag *tags;
	int tag_count;
} Ase;

// A chunk being read: a read past its end is a damaged file.
typedef struct {
	const Ase *ase;
	size_t at;
	size_t end;
} Cursor;

static unsigned long
take(Cursor *c, int bytes)
{
	unsigned long value = 0;

	if (c->end - c->at < (size_t)bytes) {
		editor_fail(c->ase->path, "damaged: a chunk is cut short at byte %lu", (unsigned long)c->at);
	}
	for (int i = 0; i < bytes; i++) {
		value |= (unsigned long)c->ase->data[c->at++] << (8 * i);
	}
	return value;
}

static int
take_signed(Cursor *c)
{
	int value = (int)take(c, 2);

	return value >= 0x8000 ? value - 0x10000 : value;
}

static void
skip(Cursor *c, size_t bytes)
{
	if (c->end - c->at < bytes) {
		editor_fail(c->ase->path, "damaged: a chunk is cut short at byte %lu", (unsigned long)c->at);
	}
	c->at += bytes;
}

static char *
take_string(Cursor *c)
{
	size_t size = take(c, 2);
	const unsigned char *from = c->ase->data + c->at;
	char *text = editor_alloc(size + 1, 1);

	skip(c, size);
	memcpy(text, from, size);
	return text;
}

static void
layer_read(Ase *a, Cursor *c)
{
	AseLayer l;
	int flags;
	int level;

	memset(&l, 0, sizeof(l));
	flags = (int)take(c, 2);
	l.type = (int)take(c, 2);
	level = (int)take(c, 2);
	skip(c, 4);
	l.blend = (int)take(c, 2);
	l.opacity = a->layer_opacity ? (int)take(c, 1) : (skip(c, 1), OPAQUE);
	skip(c, 3);
	l.name = take_string(c);
	l.background = (flags & LAYER_BACKGROUND) != 0;
	l.visible = (flags & LAYER_VISIBLE) && !(flags & LAYER_REFERENCE);
	// Its group is the last layer one level up: a layer in a hidden group is hidden.
	l.group = -1;
	for (int i = a->layer_count - 1, up = level - 1; i >= 0 && up >= 0; i--) {
		int depth = 0;
		for (int g = a->layers[i].group; g >= 0; g = a->layers[g].group) {
			depth++;
		}
		if (depth == up && a->layers[i].type == LAYER_GROUP) {
			l.group = i;
			l.visible = l.visible && a->layers[i].visible;
			break;
		}
	}
	a->layers = editor_grow(a->layers, (size_t)a->layer_count + 1, sizeof(*a->layers));
	a->layers[a->layer_count++] = l;
}

static void
cel_read(Ase *a, Cursor *c, int frame)
{
	AseCel cel;

	memset(&cel, 0, sizeof(cel));
	cel.frame = frame;
	cel.layer = (int)take(c, 2);
	cel.x = take_signed(c);
	cel.y = take_signed(c);
	cel.opacity = (int)take(c, 1);
	cel.type = (int)take(c, 2);
	cel.z = take_signed(c);
	skip(c, 5);
	if (cel.layer >= a->layer_count) {
		editor_fail(a->path, "damaged: frame %d has a cel of layer %d, and there are %d", frame, cel.layer,
			a->layer_count);
	}
	if (cel.type == CEL_LINKED) {
		cel.linked = (int)take(c, 2);
	} else if (cel.type == CEL_RAW || cel.type == CEL_ZLIB) {
		size_t size;

		cel.w = (int)take(c, 2);
		cel.h = (int)take(c, 2);
		size = (size_t)cel.w * cel.h * (a->depth / 8);
		cel.dots = editor_alloc(size, 1);
		if (cel.type == CEL_RAW) {
			const unsigned char *from = a->data + c->at;
			skip(c, size);
			memcpy(cel.dots, from, size);
		} else {
			int out = 0;
			char *dots = stbi_zlib_decode_malloc((const char *)a->data + c->at, (int)(c->end - c->at), &out);
			if (!dots || (size_t)out < size) {
				editor_fail(a->path, "damaged: frame %d, layer '%s': its dots don't unpack", frame,
					a->layers[cel.layer].name);
			}
			memcpy(cel.dots, dots, size);
			free(dots);
		}
	}
	a->cels = editor_grow(a->cels, (size_t)a->cel_count + 1, sizeof(*a->cels));
	a->cels[a->cel_count++] = cel;
}

static void
palette_read(Ase *a, Cursor *c, int frame)
{
	unsigned long first;
	unsigned long last;

	skip(c, 4);
	first = take(c, 4);
	last = take(c, 4);
	skip(c, 8);
	for (unsigned long i = first; i <= last; i++) {
		int flags = (int)take(c, 2);
		unsigned char entry[RGBA_CHANNELS];

		for (int n = 0; n < RGBA_CHANNELS; n++) {
			entry[n] = (unsigned char)take(c, 1);
		}
		if (flags & 1) {
			free(take_string(c));
		}
		if (i < EDITOR_COLORS_MAX) {
			memcpy(a->palettes[frame][i], entry, sizeof(entry));
		}
	}
}

static void
palette_old_read(Ase *a, Cursor *c, int frame, int six_bits)
{
	int packets = (int)take(c, 2);
	int at = 0;

	for (int p = 0; p < packets; p++) {
		int count;

		at += (int)take(c, 1);
		count = (int)take(c, 1);
		for (count = count ? count : EDITOR_COLORS_MAX; count > 0; count--, at++) {
			unsigned char entry[RGBA_CHANNELS] = { 0, 0, 0, OPAQUE };
			for (int n = 0; n < 3; n++) {
				int v = (int)take(c, 1);
				entry[n] = (unsigned char)(six_bits ? (v & 63) * OPAQUE / 63 : v);
			}
			if (at < EDITOR_COLORS_MAX) {
				memcpy(a->palettes[frame][at], entry, sizeof(entry));
			}
		}
	}
}

static void
tags_read(Ase *a, Cursor *c)
{
	int count = (int)take(c, 2);

	skip(c, 8);
	for (int i = 0; i < count; i++) {
		EditorTag t;
		int direction;

		t.from = (int)take(c, 2);
		t.to = (int)take(c, 2);
		direction = (int)take(c, 1);
		t.repeat = (int)take(c, 2);
		skip(c, 6 + 3 + 1);
		t.name = take_string(c);
		if (direction >= TAG_DIRECTION_COUNT || t.from > t.to || t.to >= a->frames) {
			editor_fail(a->path, "damaged: tag '%s' is frames %d to %d of %d", t.name, t.from, t.to, a->frames);
		}
		t.direction = (EditorDirection)direction;
		a->tags = editor_grow(a->tags, (size_t)a->tag_count + 1, sizeof(*a->tags));
		a->tags[a->tag_count++] = t;
	}
}

static void
ase_load(Ase *a, const char *path)
{
	Cursor c = { a, 0, 0 };
	size_t next;
	int modern = 0;

	memset(a, 0, sizeof(*a));
	a->path = path;
	a->data = (const unsigned char *)editor_read(path, &a->size);
	c.end = a->size;
	if (a->size < HEADER_SIZE || (a->data[4] | a->data[5] << 8) != HEADER_MAGIC) {
		editor_fail(path, "not an Aseprite file");
	}
	skip(&c, 6);
	a->frames = (int)take(&c, 2);
	a->w = (int)take(&c, 2);
	a->h = (int)take(&c, 2);
	a->depth = (int)take(&c, 2);
	a->layer_opacity = (take(&c, 4) & HEADER_LAYER_OPACITY) != 0;
	skip(&c, 2 + 4 + 4);
	a->transparent = (int)take(&c, 1);
	if (a->frames == 0 || a->w == 0 || a->h == 0 || a->w > SIDE_MAX || a->h > SIDE_MAX ||
	    (double)a->w * a->h * a->frames > DOTS_MAX) {
		editor_fail(path, "a sprite of %d frames of %dx%d dots", a->frames, a->w, a->h);
	}
	if (a->depth != DEPTH_RGBA && a->depth != DEPTH_GRAY && a->depth != DEPTH_INDEXED) {
		editor_fail(path, "damaged: %d bits a dot", a->depth);
	}
	a->durations = editor_alloc((size_t)a->frames, sizeof(*a->durations));
	a->palettes = editor_alloc((size_t)a->frames, sizeof(*a->palettes));

	next = HEADER_SIZE;
	for (int frame = 0; frame < a->frames; frame++) {
		unsigned long chunks;
		unsigned long more;
		size_t chunk;

		c.at = next;
		c.end = a->size;
		chunk = c.at;
		next = chunk + take(&c, 4);
		if (take(&c, 2) != FRAME_MAGIC || next > a->size || next < c.at) {
			editor_fail(path, "damaged: frame %d", frame);
		}
		chunks = take(&c, 2);
		a->durations[frame] = (int)take(&c, 2);
		skip(&c, 2);
		more = take(&c, 4);
		// The first field is 16 bits, and FFFFH says there may be more: files since then have the count in the second.
		chunks = more ? more : chunks;
		if (frame > 0) {
			memcpy(a->palettes[frame], a->palettes[frame - 1], sizeof(*a->palettes));
		}
		chunk = c.at;
		for (unsigned long i = 0; i < chunks; i++) {
			size_t size;
			int type;

			c.at = chunk;
			c.end = next;
			size = take(&c, 4);
			type = (int)take(&c, 2);
			if (size < CHUNK_HEADER_SIZE || size > next - chunk) {
				editor_fail(path, "damaged: a chunk of frame %d", frame);
			}
			chunk += size;
			c.end = chunk;
			if (type == CHUNK_LAYER) {
				layer_read(a, &c);
			} else if (type == CHUNK_CEL) {
				cel_read(a, &c, frame);
			} else if (type == CHUNK_PALETTE) {
				modern = 1;
				palette_read(a, &c, frame);
			} else if ((type == CHUNK_PALETTE_OLD || type == CHUNK_PALETTE_OLDER) && !modern) {
				palette_old_read(a, &c, frame, type == CHUNK_PALETTE_OLDER);
			} else if (type == CHUNK_TAGS) {
				tags_read(a, &c);
			}
		}
		if (frame > 0 && memcmp(a->palettes[frame], a->palettes[frame - 1], sizeof(*a->palettes)) != 0) {
			a->palette_changes = 1;
		}
	}
}

// The cel whose dots this one shows, itself unless it is linked.
static const AseCel *
cel_source(const Ase *a, const AseCel *cel)
{
	for (int hops = 0; cel->type == CEL_LINKED && hops < a->frames; hops++) {
		const AseCel *from = NULL;
		for (int i = 0; i < a->cel_count; i++) {
			if (a->cels[i].frame == cel->linked && a->cels[i].layer == cel->layer) {
				from = &a->cels[i];
			}
		}
		if (!from) {
			editor_fail(a->path, "damaged: frame %d, layer '%s' is linked to frame %d, which has no cel", cel->frame,
				a->layers[cel->layer].name, cel->linked);
		}
		cel = from;
	}
	return cel;
}

// "over" (Aseprite's normal blend) of a dot on what is under it, neither premultiplied.
static void
dot_blend(unsigned char *under, const unsigned char *over, int opacity)
{
	int alpha = (over[3] * opacity + OPAQUE / 2) / OPAQUE;
	int out;

	if (alpha == 0) {
		return;
	}
	out = alpha + under[3] - (alpha * under[3] + OPAQUE / 2) / OPAQUE;
	for (int i = 0; i < 3; i++) {
		int step = (over[i] - under[i]) * alpha;
		under[i] = (unsigned char)(under[i] + (step + (step < 0 ? -out / 2 : out / 2)) / out);
	}
	under[3] = (unsigned char)out;
}

// Frame f into its place of the picture, its cels lowest first. indices is NULL unless the sprite is indexed.
// Returns 1 when a dot is opaque and has the transparent index: the background's.
static int
frame_draw(const Ase *a, EditorPicture *p, unsigned char *indices, int f)
{
	int background_hole = 0;
	const AseCel **order = editor_alloc((size_t)a->cel_count, sizeof(*order));
	int count = 0;

	// A cel's z-index moves it that many layers up; of two at the same height, the one that moved less is lower.
	for (int i = 0; i < a->cel_count; i++) {
		const AseCel *cel = &a->cels[i];
		int at = count;

		if (cel->frame != f || !a->layers[cel->layer].visible) {
			continue;
		}
		while (at > 0) {
			const AseCel *below = order[at - 1];
			int height = cel->layer + cel->z;
			int other = below->layer + below->z;
			if (other < height || (other == height && below->z <= cel->z)) {
				break;
			}
			order[at] = below;
			at--;
		}
		order[at] = cel;
		count++;
	}

	for (int i = 0; i < count; i++) {
		const AseLayer *layer = &a->layers[order[i]->layer];
		const AseCel *cel = cel_source(a, order[i]);
		int opacity = (layer->opacity * cel->opacity + OPAQUE / 2) / OPAQUE;

		if (cel->type != CEL_RAW && cel->type != CEL_ZLIB) {
			editor_fail(a->path, "frame %d, layer '%s' is a tilemap: convert it to an image layer in Aseprite "
				"(Layer > Convert To > Layer)", f, layer->name);
		}
		if (layer->blend != BLEND_NORMAL) {
			editor_fail(a->path, "frame %d, layer '%s' has a blend mode other than Normal: merge it down in Aseprite", f,
				layer->name);
		}
		if (indices && opacity != OPAQUE) {
			editor_fail(a->path, "frame %d, layer '%s' is translucent: an indexed sprite's palette hasn't the mixed "
				"colours", f, layer->name);
		}
		for (int y = 0; y < cel->h; y++) {
			for (int x = 0; x < cel->w; x++) {
				const unsigned char *from = cel->dots + ((size_t)y * cel->w + x) * (a->depth / 8);
				unsigned char rgba[RGBA_CHANNELS];
				int px = cel->x + x;
				int py = cel->y + y;
				size_t at;

				if (px < 0 || px >= a->w || py < 0 || py >= a->h) {
					continue;
				}
				at = ((size_t)f * a->h + py) * a->w + px;
				if (a->depth == DEPTH_RGBA) {
					memcpy(rgba, from, sizeof(rgba));
				} else if (a->depth == DEPTH_GRAY) {
					rgba[0] = rgba[1] = rgba[2] = from[0];
					rgba[3] = from[1];
				} else {
					if (*from == a->transparent && !layer->background) {
						continue;
					}
					memcpy(rgba, a->palettes[f][*from], sizeof(rgba));
					background_hole |= *from == a->transparent;
					indices[at] = *from;
				}
				dot_blend(p->rgba + at * RGBA_CHANNELS, rgba, opacity);
			}
		}
	}
	free((void *)order);
	return background_hole;
}

void
aseprite_picture(EditorPicture *p, const char *path)
{
	Ase a;
	int hole = 0;

	ase_load(&a, path);
	p->w = a.w;
	p->h = a.h * a.frames;
	p->frame_w = a.w;
	p->frame_h = a.h;
	p->frames = a.frames;
	p->rgba = editor_alloc((size_t)p->w * p->h, RGBA_CHANNELS);
	if (a.depth == DEPTH_INDEXED) {
		p->indices = editor_alloc((size_t)p->w * p->h, 1);
		memset(p->indices, a.transparent, (size_t)p->w * p->h);
	}
	for (int f = 0; f < a.frames; f++) {
		hole |= frame_draw(&a, p, p->indices, f);
	}
	if (!p->indices) {
		return;
	}
	// One palette for the sheet, whose index 0 the VDPs draw nothing for: a sprite that isn't so is numbered anew.
	if (hole || a.palette_changes) {
		editor_note(path, "its palette isn't kept, its colours are numbered as they appear: %s",
			hole ? "its background uses the transparent index" : "it has another in some frame");
		free(p->indices);
		p->indices = NULL;
		return;
	}
	for (int i = 0; i < EDITOR_COLORS_MAX; i++) {
		const unsigned char *c = a.palettes[0][i];
		p->palette[i] = rgb1555_word(c[0], c[1], c[2], c[3]);
	}
	// The transparent index and 0 change places.
	p->palette[a.transparent] = p->palette[0];
	p->palette[0] = RGB1555_TRANS;
	for (size_t i = 0; i < (size_t)p->w * p->h; i++) {
		int index = p->indices[i];
		index = index == a.transparent ? 0 : index == 0 ? a.transparent : index;
		// A palette's own transparent colour draws nothing either.
		p->indices[i] = (unsigned char)(p->palette[index] == RGB1555_TRANS ? 0 : index);
	}
}

void
aseprite_animation(EditorAnimation *out, const char *path)
{
	Ase a;

	ase_load(&a, path);
	out->frames = a.frames;
	out->durations = a.durations;
	out->tags = a.tags;
	out->tag_count = a.tag_count;
}
