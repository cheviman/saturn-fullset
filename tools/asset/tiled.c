/**
 *    Name:         tiled.c
 *    Description:  Tiled's maps for satasset (#691): the tile layers of a .tmj or .tmx as a picture, its object layers
 *                  as a table and a tile layer as a grid of numbers. Written from "JSON Map Format", "TMX Map Format"
 *                  and "Global Tile IDs" of Tiled's manual.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "editor.h"
#include "pixel.h"
#include "stb_image.h"

// A global tile ID: the tile from its set's firstgid on, under the flips ("Global Tile IDs"). The fourth bit is the
// hexagonal maps' turn, which an orthogonal one ignores.
#define GID_FLIP_H 0x80000000UL
#define GID_FLIP_V 0x40000000UL
#define GID_FLIP_D 0x20000000UL
#define GID_MASK 0x0FFFFFFFUL

// A side in tiles past any map: 4096 dots of 8.
#define SIDE_MAX 4096
// A collection of pictures' last tile: a table of them all is kept.
#define COLLECTION_MAX 0xFFFF

typedef struct {
	int first;           // firstgid
	char *path;          // the file its pictures are beside: its own, or the map's
	cJSON *json;
	const char *name;
	int tile_w;
	int tile_h;
	int spacing;
	int margin;
	int columns;         // 0 for a collection of pictures
	int count;
	const EditorImage *image;
	const EditorImage **pictures; // a collection's, by tile
} TileSet;

typedef struct {
	const char *path;
	cJSON *json;
	int w;               // in tiles
	int h;
	int tile_w;
	int tile_h;
	TileSet *sets;
	int set_count;
} Map;

static int
is_xml(const char *path)
{
	size_t n = strlen(path);

	return n > 1 && (path[n - 1] == 'x' || path[n - 1] == 'X');
}

static cJSON *
file_load(const char *path)
{
	size_t size = 0;
	char *text;
	cJSON *json;

	if (!is_xml(path)) {
		return editor_json(path);
	}
	text = editor_read(path, &size);
	json = tiled_xml_parse(path, text, size);
	free(text);
	return json;
}

// An image, with the tile set's transparent colour, if it has one, made so.
static const EditorImage *
image_load(const TileSet *s, const char *name, const char *trans)
{
	const EditorImage *image = editor_image(editor_beside(s->path, name));

	if (*trans) {
		unsigned long color = strtoul(trans + (*trans == '#'), NULL, 16) & 0xFFFFFF;
		for (size_t i = 0; i < (size_t)image->w * image->h; i++) {
			unsigned char *dot = image->rgba + i * RGBA_CHANNELS;
			if (((unsigned long)dot[0] << 16 | (unsigned long)dot[1] << 8 | dot[2]) == color) {
				dot[3] = 0;
			}
		}
	}
	return image;
}

static void
set_load(const Map *m, TileSet *s, const cJSON *item)
{
	const char *source = json_text(item, "source");
	const char *image;

	s->first = json_int(item, "firstgid", 1);
	if (*source) {
		s->path = editor_beside(m->path, source);
		s->json = file_load(s->path);
	} else {
		s->path = editor_strdup(m->path);
		s->json = cJSON_Duplicate(item, 1);
	}
	s->name = json_text(s->json, "name");
	s->tile_w = json_int(s->json, "tilewidth", 0);
	s->tile_h = json_int(s->json, "tileheight", 0);
	s->spacing = json_int(s->json, "spacing", 0);
	s->margin = json_int(s->json, "margin", 0);
	s->columns = json_int(s->json, "columns", 0);
	s->count = json_int(s->json, "tilecount", 0);
	if (s->tile_w <= 0 || s->tile_h <= 0 || s->tile_w > SIDE_MAX || s->tile_h > SIDE_MAX || s->spacing < 0 ||
	    s->spacing > SIDE_MAX || s->margin < 0 || s->margin > SIDE_MAX) {
		editor_fail(s->path, "tile set '%s' has no tile size", s->name);
	}
	image = json_text(s->json, "image");
	if (*image) {
		s->image = image_load(s, image, json_text(s->json, "transparentcolor"));
		if (s->columns <= 0) {
			s->columns = (s->image->w - 2 * s->margin + s->spacing) / (s->tile_w + s->spacing);
		}
		if (s->columns <= 0) {
			editor_fail(s->path, "tile set '%s': its picture is narrower than a tile", s->name);
		}
	} else {
		const cJSON *tile;

		s->columns = 0;
		s->count = 0;
		cJSON_ArrayForEach(tile, cJSON_GetObjectItemCaseSensitive(s->json, "tiles")) {
			int id = json_int(tile, "id", -1);
			const char *picture = json_text(tile, "image");

			if (id < 0 || !*picture) {
				continue;
			}
			if (id > COLLECTION_MAX) {
				editor_fail(s->path, "tile set '%s' has a tile %d: satasset reads up to %d in a collection of pictures", s->name,
					id, COLLECTION_MAX);
			}
			if (id >= s->count) {
				s->pictures = editor_grow((void *)s->pictures, (size_t)id + 1, sizeof(*s->pictures));
				while (s->count <= id) {
					s->pictures[s->count++] = NULL;
				}
			}
			s->pictures[id] = image_load(s, picture, "");
		}
	}
}

static void
map_load(Map *m, const char *path)
{
	const char *orientation;
	const cJSON *item;

	memset(m, 0, sizeof(*m));
	m->path = path;
	m->json = file_load(path);
	orientation = json_text(m->json, "orientation");
	if (strcmp(orientation, "orthogonal") != 0) {
		editor_fail(path, "its orientation is '%s': only an orthogonal map has a VDP2 plane's cells", orientation);
	}
	if (json_true(m->json, "infinite", 0)) {
		editor_fail(path, "the map is infinite: clear Infinite in Tiled's Map Properties");
	}
	m->w = json_int(m->json, "width", 0);
	m->h = json_int(m->json, "height", 0);
	m->tile_w = json_int(m->json, "tilewidth", 0);
	m->tile_h = json_int(m->json, "tileheight", 0);
	if (m->w <= 0 || m->h <= 0 || m->tile_w <= 0 || m->tile_h <= 0 || m->w > SIDE_MAX || m->h > SIDE_MAX ||
	    m->tile_w > SIDE_MAX || m->tile_h > SIDE_MAX) {
		editor_fail(path, "a map of %dx%d tiles of %dx%d dots", m->w, m->h, m->tile_w, m->tile_h);
	}
	cJSON_ArrayForEach(item, cJSON_GetObjectItemCaseSensitive(m->json, "tilesets")) {
		m->sets = editor_grow(m->sets, (size_t)m->set_count + 1, sizeof(*m->sets));
		memset(&m->sets[m->set_count], 0, sizeof(*m->sets));
		set_load(m, &m->sets[m->set_count], item);
		m->set_count++;
	}
}

// The tile set a gid (without its flips) is from, and its tile there.
static const TileSet *
set_of(const Map *m, unsigned long gid, int *tile)
{
	const TileSet *best = NULL;

	for (int i = 0; i < m->set_count; i++) {
		if ((unsigned long)m->sets[i].first <= gid && (!best || m->sets[i].first > best->first)) {
			best = &m->sets[i];
		}
	}
	if (!best) {
		editor_fail(m->path, "tile ID %lu is in none of its tile sets", gid);
	}
	*tile = (int)(gid - (unsigned long)best->first);
	return best;
}

static int
base64_value(char c)
{
	static const char ALPHABET[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	const char *p = c ? strchr(ALPHABET, c) : NULL;

	return p ? (int)(p - ALPHABET) : -1;
}

// RFC 1952, 2.3: where a gzip member's deflate data starts, or -1.
static int
gzip_start(const unsigned char *d, int size)
{
	int at = 10;
	int flags;

	if (size < 18 || d[0] != 0x1F || d[1] != 0x8B || d[2] != 8) {
		return -1;
	}
	flags = d[3];
	if (flags & 4) {
		at += 2 + d[at] + d[at + 1] * 256;
	}
	for (int field = 8; field <= 16; field *= 2) {
		if (flags & field) {
			while (at < size && d[at]) {
				at++;
			}
			at++;
		}
	}
	if (flags & 2) {
		at += 2;
	}
	return at < size ? at : -1;
}

// A number as a gid, 0 for one that can't be.
static uint32_t
json_gid(const cJSON *item)
{
	return cJSON_IsNumber(item) && item->valuedouble >= 0 && item->valuedouble <= 0xFFFFFFFFUL ?
		(uint32_t)item->valuedouble : 0;
}

// A layer's gids: "data" as an array, or base64 of little-endian 32 bit words, compressed or not.
static uint32_t *
data_read(const Map *m, const cJSON *layer)
{
	const char *name = json_text(layer, "name");
	const cJSON *data = cJSON_GetObjectItemCaseSensitive(layer, "data");
	int count = m->w * m->h;
	uint32_t *gids = editor_alloc((size_t)count, sizeof(*gids));

	if (json_int(layer, "width", m->w) != m->w || json_int(layer, "height", m->h) != m->h) {
		editor_fail(m->path, "layer '%s' isn't the map's size", name);
	}
	if (cJSON_IsArray(data)) {
		const cJSON *gid;
		int n = 0;

		cJSON_ArrayForEach(gid, data) {
			if (n < count) {
				gids[n] = json_gid(gid);
			}
			n++;
		}
		if (n != count) {
			editor_fail(m->path, "layer '%s' has %d tiles, its size is %d", name, n, count);
		}
		return gids;
	}
	if (!cJSON_IsString(data)) {
		editor_fail(m->path, "layer '%s' has no data", name);
	}

	const char *text = data->valuestring;
	const char *compression = json_text(layer, "compression");
	unsigned char *bytes = editor_alloc(strlen(text), 1);
	int size = 0;
	unsigned long bits = 0;
	int held = 0;
	for (; *text; text++) {
		int v = base64_value(*text);
		if (v < 0) {
			continue;
		}
		bits = (bits << 6 | (unsigned long)v) & 0xFFFFFF;
		held += 6;
		if (held >= 8) {
			held -= 8;
			bytes[size++] = (unsigned char)(bits >> held);
		}
	}
	if (*compression) {
		char *out = NULL;
		int out_size = 0;

		if (strcmp(compression, "zlib") == 0) {
			out = stbi_zlib_decode_malloc((const char *)bytes, size, &out_size);
		} else if (strcmp(compression, "gzip") == 0) {
			int start = gzip_start(bytes, size);
			if (start >= 0) {
				out = stbi_zlib_decode_noheader_malloc((const char *)bytes + start, size - start, &out_size);
			}
		} else {
			editor_fail(m->path, "layer '%s' is compressed with %s, which satasset doesn't read: choose CSV or Base64 "
				"with zlib or gzip as Tile Layer Format in Tiled's Map Properties", name, compression);
		}
		if (!out) {
			editor_fail(m->path, "layer '%s': its %s data is damaged", name, compression);
		}
		free(bytes);
		bytes = (unsigned char *)out;
		size = out_size;
	}
	if (size != count * 4) {
		editor_fail(m->path, "layer '%s' has %d bytes of tiles, its size is %d", name, size, count * 4);
	}
	for (int i = 0; i < count; i++) {
		const unsigned char *b = bytes + (size_t)i * 4;
		gids[i] = (uint32_t)b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24;
	}
	free(bytes);
	return gids;
}

// Every layer of a type, the groups' among them, lowest first. visible says whether it and its groups are.
typedef struct {
	const cJSON *json;
	char *name;          // its groups' names before its own: "group/layer"
	int visible;
} Layer;

typedef struct {
	Layer *layers;
	int count;
} Layers;

static void
layers_find(Layers *l, const cJSON *parent, const char *type, const char *prefix, int visible)
{
	const cJSON *item;

	cJSON_ArrayForEach(item, cJSON_GetObjectItemCaseSensitive(parent, "layers")) {
		const char *own = json_text(item, "name");
		char *name = editor_alloc(strlen(prefix) + strlen(own) + 2, 1);
		int shown = visible && json_true(item, "visible", 1);

		strcat(strcat(strcpy(name, prefix), *prefix ? "/" : ""), own);
		if (strcmp(json_text(item, "type"), "group") == 0) {
			layers_find(l, item, type, name, shown);
		} else if (strcmp(json_text(item, "type"), type) == 0) {
			l->layers = editor_grow(l->layers, (size_t)l->count + 1, sizeof(*l->layers));
			l->layers[l->count].json = item;
			l->layers[l->count].name = name;
			l->layers[l->count++].visible = shown;
		}
	}
}

// The layers of the type, or the one called wanted: by its own name or with its groups' before it.
static void
layers_get(Layers *l, const Map *m, const char *type, const char *what, const char *wanted)
{
	int found = -1;

	memset(l, 0, sizeof(*l));
	layers_find(l, m->json, type, "", 1);
	if (!wanted) {
		return;
	}
	for (int i = 0; i < l->count; i++) {
		if (strcmp(l->layers[i].name, wanted) == 0 || strcmp(json_text(l->layers[i].json, "name"), wanted) == 0) {
			if (found >= 0) {
				editor_fail(m->path, "two %s layers are called '%s': say its group too, '%s'", what, wanted,
					l->layers[found].name);
			}
			found = i;
		}
	}
	if (found < 0) {
		editor_fail(m->path, "it has no %s layer '%s'", what, wanted);
	}
	l->layers[0] = l->layers[found];
	l->layers[0].visible = 1;
	l->count = 1;
}

static void
layer_notes(const Map *m, const Layer *l)
{
	if (json_number(l->json, "opacity", 1) < 1 || *json_text(l->json, "tintcolor")) {
		editor_note(m->path, "layer '%s' is drawn as its tiles are: its opacity and tint aren't in the output", l->name);
	}
	if (json_number(l->json, "offsetx", 0) != 0 || json_number(l->json, "offsety", 0) != 0) {
		editor_note(m->path, "layer '%s' is drawn at the map's corner: its offset is the program's scroll", l->name);
	}
}

void
tiled_picture(EditorPicture *p, const char *path, const char *layer)
{
	Map m;
	Layers l;
	int drawn = 0;

	map_load(&m, path);
	layers_get(&l, &m, "tilelayer", "tile", layer);
	if ((long)m.w * m.tile_w > SIDE_MAX || (long)m.h * m.tile_h > SIDE_MAX) {
		editor_fail(path, "%dx%d tiles of %dx%d dots are larger than %dx%d dots", m.w, m.h, m.tile_w, m.tile_h,
			SIDE_MAX, SIDE_MAX);
	}
	p->w = m.w * m.tile_w;
	p->h = m.h * m.tile_h;
	p->cell_w = m.tile_w;
	p->cell_h = m.tile_h;
	p->rgba = editor_alloc((size_t)p->w * p->h, RGBA_CHANNELS);
	p->tiles = editor_alloc((size_t)m.w * m.h, sizeof(*p->tiles));
	p->sets = editor_alloc((size_t)m.w * m.h, sizeof(*p->sets));
	for (int i = 0; i < m.w * m.h; i++) {
		p->tiles[i] = -1;
	}

	for (int n = 0; n < l.count; n++) {
		uint32_t *gids;

		if (!l.layers[n].visible) {
			continue;
		}
		drawn++;
		layer_notes(&m, &l.layers[n]);
		gids = data_read(&m, l.layers[n].json);
		for (int i = 0; i < m.w * m.h; i++) {
			unsigned long gid = gids[i] & GID_MASK;
			int flip = ((gids[i] & GID_FLIP_H) ? FLIP_H : 0) | ((gids[i] & GID_FLIP_V) ? FLIP_V : 0) |
				((gids[i] & GID_FLIP_D) ? FLIP_D : 0);
			const TileSet *s;
			const EditorImage *image;
			int tile = 0;
			// 64 bits: a damaged file's tile number times its size is past 32.
			long long sx = 0;
			long long sy = 0;

			if (gid == 0) {
				continue;
			}
			s = set_of(&m, gid, &tile);
			if (s->image) {
				image = s->image;
				sx = s->margin + (long long)(tile % s->columns) * (s->tile_w + s->spacing);
				sy = s->margin + (long long)(tile / s->columns) * (s->tile_h + s->spacing);
			} else {
				image = tile < s->count ? s->pictures[tile] : NULL;
			}
			if (!image || sx + m.tile_w > image->w || sy + m.tile_h > image->h) {
				editor_fail(path, "layer '%s', column %d, row %d: tile %d is outside tile set '%s'", l.layers[n].name,
					i % m.w, i / m.w, tile, s->name);
			}
			if ((s->image ? s->tile_w : image->w) != m.tile_w || (s->image ? s->tile_h : image->h) != m.tile_h) {
				editor_fail(path, "layer '%s', column %d, row %d: tile %d of '%s' is %dx%d dots and the map's are %dx%d",
					l.layers[n].name, i % m.w, i / m.w, tile, s->name, s->image ? s->tile_w : image->w,
					s->image ? s->tile_h : image->h, m.tile_w, m.tile_h);
			}
			editor_tile_draw(p, image, (int)sx, (int)sy, m.tile_w, m.tile_h, i % m.w * m.tile_w, i / m.w * m.tile_h, flip);
			p->tiles[i] = tile;
			p->sets[i] = s->name;
		}
		free(gids);
	}
	if (drawn == 0) {
		editor_fail(path, "it has no visible tile layer");
	}
}

void
tiled_grid(EditorGrid *g, const char *path, const char *layer)
{
	Map m;
	Layers l;
	uint32_t *gids;
	const TileSet *only = NULL;

	map_load(&m, path);
	layers_get(&l, &m, "tilelayer", "tile", layer);
	if (l.count != 1) {
		editor_fail(path, "it has %d tile layers: say which one is the grid (LAYER)", l.count);
	}
	if (m.tile_w != m.tile_h) {
		editor_fail(path, "its tiles are %dx%d dots, and a grid's cells are square", m.tile_w, m.tile_h);
	}
	gids = data_read(&m, l.layers[0].json);
	g->w = m.w;
	g->h = m.h;
	g->cell = m.tile_w;
	g->values = editor_alloc((size_t)m.w * m.h, sizeof(*g->values));
	for (int i = 0; i < m.w * m.h; i++) {
		int tile = 0;
		const TileSet *s;

		if ((gids[i] & GID_MASK) == 0) {
			continue;
		}
		s = set_of(&m, gids[i] & GID_MASK, &tile);
		if (only && s != only) {
			editor_fail(path, "layer '%s', column %d, row %d: a tile of '%s' beside ones of '%s': a grid's numbers are "
				"one tile set's", l.layers[0].name, i % m.w, i / m.w, s->name, only->name);
		}
		only = s;
		g->values[i] = tile + 1;
	}
	// A tile's class is its number's name.
	if (only) {
		const cJSON *tile;

		cJSON_ArrayForEach(tile, cJSON_GetObjectItemCaseSensitive(only->json, "tiles")) {
			const char *name = json_text(tile, "type");
			name = *name ? name : json_text(tile, "class");
			if (*name) {
				g->names = editor_grow(g->names, (size_t)g->name_count + 1, sizeof(*g->names));
				g->name_values = editor_grow(g->name_values, (size_t)g->name_count + 1, sizeof(*g->name_values));
				g->names[g->name_count] = editor_strdup(name);
				g->name_values[g->name_count++] = json_int(tile, "id", 0) + 1;
			}
		}
	}
}

static void
properties_read(const char *path, EditorObject *o, const cJSON *object)
{
	const cJSON *item;

	cJSON_ArrayForEach(item, cJSON_GetObjectItemCaseSensitive(object, "properties")) {
		const char *name = json_text(item, "name");
		const char *type = json_text(item, "type");
		const char *text = json_text(item, "value");
		double number = json_number(item, "value", 0);
		uint16_t color = 0;

		if (strcmp(type, "int") == 0) {
			editor_prop_add(o, name, PROP_INT, number, NULL);
		} else if (strcmp(type, "float") == 0) {
			editor_prop_add(o, name, PROP_FIX, number, NULL);
		} else if (strcmp(type, "bool") == 0) {
			editor_prop_add(o, name, PROP_BOOL, json_true(item, "value", 0), NULL);
		} else if (strcmp(type, "color") == 0) {
			if (*text && editor_color(text, &color)) {
				editor_fail(path, "object %s's property '%s' is no colour: '%s'", o->id, name, text);
			}
			editor_prop_add(o, name, PROP_COLOR, color, NULL);
		} else if (strcmp(type, "object") == 0) {
			char id[32];
			snprintf(id, sizeof(id), "%.0f", number);
			editor_prop_add(o, name, PROP_OBJECT, 0, id);
		} else if (strcmp(type, "string") == 0 || strcmp(type, "file") == 0 || !*type) {
			editor_prop_add(o, name, PROP_STRING, 0, text);
		} else {
			editor_note(path, "object %s's property '%s' isn't in the output: it is a %s", o->id, name, type);
		}
	}
}

static void
points_read(EditorObject *o, const cJSON *points, EditorShape shape)
{
	const cJSON *point;

	o->shape = shape;
	cJSON_ArrayForEach(point, points) {
		o->points = editor_grow(o->points, ((size_t)o->point_count + 1) * 2, sizeof(*o->points));
		o->points[o->point_count * 2] = json_number(point, "x", 0);
		o->points[o->point_count * 2 + 1] = json_number(point, "y", 0);
		o->point_count++;
	}
}

void
tiled_objects(EditorObjects *out, const char *path, const char *layer)
{
	Map m;
	Layers l;

	map_load(&m, path);
	layers_get(&l, &m, "objectgroup", "object", layer);
	if (l.count == 0) {
		editor_fail(path, "it has no object layer");
	}
	for (int n = 0; n < l.count; n++) {
		int number = editor_layer_add(out, l.layers[n].name);
		double dx = json_number(l.layers[n].json, "offsetx", 0);
		double dy = json_number(l.layers[n].json, "offsety", 0);
		const cJSON *item;

		cJSON_ArrayForEach(item, cJSON_GetObjectItemCaseSensitive(l.layers[n].json, "objects")) {
			EditorObject *o = editor_object_add(out);
			const char *type = json_text(item, "type");
			unsigned long gid = json_gid(cJSON_GetObjectItemCaseSensitive(item, "gid"));
			const cJSON *text = cJSON_GetObjectItemCaseSensitive(item, "text");
			char id[32];

			snprintf(id, sizeof(id), "%d", json_int(item, "id", 0));
			if (*json_text(item, "template")) {
				editor_fail(path, "object %s is from the template '%s', which satasset doesn't read: Detach it in Tiled",
					id, json_text(item, "template"));
			}
			o->id = editor_strdup(id);
			o->name = editor_strdup(json_text(item, "name"));
			o->type = editor_strdup(*type ? type : json_text(item, "class"));
			o->layer = number;
			o->x = json_number(item, "x", 0) + dx;
			o->y = json_number(item, "y", 0) + dy;
			o->w = json_number(item, "width", 0);
			o->h = json_number(item, "height", 0);
			o->rotation = json_number(item, "rotation", 0);
			if (gid) {
				const TileSet *s = set_of(&m, gid & GID_MASK, &o->tile);
				const char *corner = json_text(s->json, "objectalignment");
				// A tile object's place is its bottom left corner, unless its tile set says another.
				if (*corner && strcmp(corner, "unspecified") != 0 && strcmp(corner, "bottomleft") != 0 &&
				    strcmp(corner, "topleft") != 0) {
					editor_fail(path, "object %s: tile set '%s' aligns its objects at %s: satasset reads bottomleft and "
						"topleft", id, s->name, corner);
				}
				if (strcmp(corner, "topleft") != 0) {
					if (o->rotation != 0) {
						editor_fail(path, "object %s: a tile object turned about its bottom corner", id);
					}
					o->y -= o->h;
				}
				o->flip = ((gid & GID_FLIP_H) ? FLIP_H : 0) | ((gid & GID_FLIP_V) ? FLIP_V : 0);
			}
			if (json_true(item, "point", 0)) {
				o->shape = SHAPE_POINT;
			} else if (json_true(item, "ellipse", 0)) {
				o->shape = SHAPE_ELLIPSE;
			} else if (cJSON_GetObjectItemCaseSensitive(item, "polygon")) {
				points_read(o, cJSON_GetObjectItemCaseSensitive(item, "polygon"), SHAPE_POLYGON);
			} else if (cJSON_GetObjectItemCaseSensitive(item, "polyline")) {
				points_read(o, cJSON_GetObjectItemCaseSensitive(item, "polyline"), SHAPE_POLYLINE);
			}
			if (text) {
				editor_prop_add(o, "text", PROP_STRING, 0, json_text(text, "text"));
			}
			properties_read(path, o, item);
		}
	}
}
