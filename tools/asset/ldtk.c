/**
 *    Name:         ldtk.c
 *    Description:  LDtk's levels for satasset (#691): a level's tile and auto layers as a picture, its entities as a
 *                  table and an IntGrid layer as a grid of numbers. Written from "LDtk Json structure" of LDtk's
 *                  documentation (jsonVersion 1.x).
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "editor.h"
#include "pixel.h"

// A level's side in dots, satasset's largest picture.
#define SIDE_MAX 4096
// Room for a list of level names in a message.
#define NAMES_MAX 512

typedef struct {
	const char *path;
	cJSON *json;
	const cJSON *level;
	int w;               // dots
	int h;
} Level;

static void
levels_scan(const cJSON *levels, const char *wanted, const cJSON **found, int *count, char *names)
{
	const cJSON *item;

	cJSON_ArrayForEach(item, levels) {
		const char *name = json_text(item, "identifier");

		(*count)++;
		if (strlen(names) + strlen(name) + 3 < NAMES_MAX) {
			strcat(strcat(names, *names ? ", " : ""), name);
		}
		if (!wanted || strcmp(name, wanted) == 0) {
			*found = item;
		}
	}
}

static void
level_load(Level *l, const char *path, const char *wanted)
{
	const cJSON *world;
	const cJSON *found = NULL;
	const char *external;
	char names[NAMES_MAX] = "";
	int count = 0;

	l->path = path;
	l->json = editor_json(path);
	levels_scan(cJSON_GetObjectItemCaseSensitive(l->json, "levels"), wanted, &found, &count, names);
	// A project with several worlds has its levels in them.
	cJSON_ArrayForEach(world, cJSON_GetObjectItemCaseSensitive(l->json, "worlds")) {
		levels_scan(cJSON_GetObjectItemCaseSensitive(world, "levels"), wanted, &found, &count, names);
	}
	if (count == 0) {
		editor_fail(path, "it has no level");
	}
	if (!wanted && count > 1) {
		editor_fail(path, "it has %d levels: say which one (LEVEL): %s", count, names);
	}
	if (!found) {
		editor_fail(path, "it has no level '%s': it has %s", wanted, names);
	}
	// "Save levels to separate files": the project has the level with no layers, and its file the whole.
	external = json_text(found, "externalRelPath");
	if (*external) {
		found = editor_json(editor_beside(path, external));
	}
	l->level = found;
	l->w = json_int(found, "pxWid", 0);
	l->h = json_int(found, "pxHei", 0);
	if (l->w <= 0 || l->h <= 0 || l->w > SIDE_MAX || l->h > SIDE_MAX) {
		editor_fail(path, "level '%s' is %dx%d dots, and satasset takes up to %dx%d", json_text(found, "identifier"),
			l->w, l->h, SIDE_MAX, SIDE_MAX);
	}
}

static const cJSON *
layers_of(const Level *l)
{
	const cJSON *layers = cJSON_GetObjectItemCaseSensitive(l->level, "layerInstances");

	if (!cJSON_IsArray(layers)) {
		editor_fail(l->path, "level '%s' has no layers", json_text(l->level, "identifier"));
	}
	return layers;
}

// The layer called wanted, whose list is there to say when it isn't.
static const cJSON *
layer_named(const Level *l, const char *wanted)
{
	const cJSON *item;

	cJSON_ArrayForEach(item, layers_of(l)) {
		if (strcmp(json_text(item, "__identifier"), wanted) == 0) {
			return item;
		}
	}
	editor_fail(l->path, "level '%s' has no layer '%s'", json_text(l->level, "identifier"), wanted);
}

// The definition with this uid in one of defs' lists.
static const cJSON *
definition(const Level *l, const char *list, int uid)
{
	const cJSON *defs = cJSON_GetObjectItemCaseSensitive(l->json, "defs");
	const cJSON *item;

	cJSON_ArrayForEach(item, cJSON_GetObjectItemCaseSensitive(defs, list)) {
		if (json_int(item, "uid", -1) == uid) {
			return item;
		}
	}
	return NULL;
}

static void
tiles_draw(const Level *l, EditorPicture *p, const cJSON *layer, const char *list)
{
	const char *name = json_text(layer, "__identifier");
	const char *file = json_text(layer, "__tilesetRelPath");
	int uid = json_int(layer, "__tilesetDefUid", -1);
	int x0 = json_int(layer, "__pxTotalOffsetX", 0);
	int y0 = json_int(layer, "__pxTotalOffsetY", 0);
	const cJSON *tiles = cJSON_GetObjectItemCaseSensitive(layer, list);
	const cJSON *set;
	const cJSON *item;
	const EditorImage *image;
	int side;

	if (cJSON_GetArraySize(tiles) == 0) {
		return;
	}
	set = definition(l, "tilesets", uid);
	if (!set || !*file) {
		editor_fail(l->path, "layer '%s' has tiles of a tile set with no picture file (LDtk's own icons aren't one)", name);
	}
	side = json_int(set, "tileGridSize", 0);
	if (side <= 0 || side != p->cell_w) {
		editor_fail(l->path, "layer '%s': tile set '%s' has %d-dot tiles, and the cells are %d", name,
			json_text(set, "identifier"), side, p->cell_w);
	}
	image = editor_image(editor_beside(l->path, file));
	cJSON_ArrayForEach(item, tiles) {
		const cJSON *px = cJSON_GetObjectItemCaseSensitive(item, "px");
		const cJSON *src = cJSON_GetObjectItemCaseSensitive(item, "src");
		int x;
		int y;
		int sx;
		int sy;

		if (cJSON_GetArraySize(px) != 2 || cJSON_GetArraySize(src) != 2) {
			editor_fail(l->path, "layer '%s' has a tile with no place", name);
		}
		x = cJSON_GetArrayItem(px, 0)->valueint;
		y = cJSON_GetArrayItem(px, 1)->valueint;
		if (abs(x0) > SIDE_MAX || abs(y0) > SIDE_MAX || x < -SIDE_MAX || x > SIDE_MAX || y < -SIDE_MAX || y > SIDE_MAX) {
			editor_fail(l->path, "layer '%s' has a tile at (%d, %d)", name, x, y);
		}
		x += x0;
		y += y0;
		sx = cJSON_GetArrayItem(src, 0)->valueint;
		sy = cJSON_GetArrayItem(src, 1)->valueint;
		if (sx < 0 || sy < 0 || sx > image->w - side || sy > image->h - side) {
			editor_fail(l->path, "layer '%s', column %d, row %d: tile %d is outside '%s'", name, x / side, y / side,
				json_int(item, "t", 0), file);
		}
		if (json_number(item, "a", 1) < 1) {
			editor_note(l->path, "layer '%s', column %d, row %d: the tile is drawn whole, its opacity isn't in the output",
				name, x / side, y / side);
		}
		// f: bit 0 is the flip in X and bit 1 in Y, as FLIP_H and FLIP_V.
		editor_tile_draw(p, image, sx, sy, side, side, x, y, json_int(item, "f", 0) & (FLIP_H | FLIP_V));
		if (x >= 0 && y >= 0 && x / side < p->w / side && y / side < p->h / side) {
			int cell = y / side * (p->w / side) + x / side;
			p->tiles[cell] = json_int(item, "t", 0);
			p->sets[cell] = json_text(set, "identifier");
		}
	}
}

void
ldtk_picture(EditorPicture *p, const char *path, const char *layer, const char *level)
{
	Level l;
	const cJSON *layers;
	const cJSON *only = NULL;
	int drawn = 0;

	level_load(&l, path, level);
	layers = layers_of(&l);
	if (layer) {
		only = layer_named(&l, layer);
	}
	p->w = l.w;
	p->h = l.h;
	p->rgba = editor_alloc((size_t)p->w * p->h, RGBA_CHANNELS);
	// The first layer is the one over the others.
	for (int i = cJSON_GetArraySize(layers) - 1; i >= 0; i--) {
		const cJSON *item = cJSON_GetArrayItem(layers, i);
		int side = json_int(item, "__gridSize", 0);

		if (only ? item != only : !json_true(item, "visible", 1)) {
			continue;
		}
		if (cJSON_GetArraySize(cJSON_GetObjectItemCaseSensitive(item, "gridTiles")) == 0 &&
		    cJSON_GetArraySize(cJSON_GetObjectItemCaseSensitive(item, "autoLayerTiles")) == 0) {
			continue;
		}
		if (p->cell_w == 0) {
			if (side <= 0 || p->w % side != 0 || p->h % side != 0) {
				editor_fail(path, "layer '%s': level '%s' is %dx%d dots, not a whole number of %d-dot cells",
					json_text(item, "__identifier"), json_text(l.level, "identifier"), p->w, p->h, side);
			}
			p->cell_w = p->cell_h = side;
			p->tiles = editor_alloc((size_t)(p->w / side) * (p->h / side), sizeof(*p->tiles));
			p->sets = editor_alloc((size_t)(p->w / side) * (p->h / side), sizeof(*p->sets));
			for (int n = 0; n < p->w / side * (p->h / side); n++) {
				p->tiles[n] = -1;
			}
		} else if (side != p->cell_w) {
			editor_fail(path, "layer '%s' has %d-dot cells and the ones under it %d: convert each with LAYER",
				json_text(item, "__identifier"), side, p->cell_w);
		}
		if (json_number(item, "__opacity", 1) < 1) {
			editor_note(path, "layer '%s' is drawn whole: its opacity isn't in the output", json_text(item, "__identifier"));
		}
		tiles_draw(&l, p, item, "autoLayerTiles");
		tiles_draw(&l, p, item, "gridTiles");
		drawn++;
	}
	if (drawn == 0) {
		editor_fail(path, "level '%s' has no %s with tiles", json_text(l.level, "identifier"),
			only ? "such layer" : "visible layer");
	}
}

void
ldtk_grid(EditorGrid *g, const char *path, const char *layer, const char *level)
{
	Level l;
	const cJSON *found = NULL;
	const cJSON *item;
	const cJSON *values;
	int count = 0;
	int n = 0;

	level_load(&l, path, level);
	cJSON_ArrayForEach(item, layers_of(&l)) {
		if (strcmp(json_text(item, "__type"), "IntGrid") == 0 &&
		    (!layer || strcmp(json_text(item, "__identifier"), layer) == 0)) {
			found = item;
			count++;
		}
	}
	if (count != 1) {
		if (layer) {
			editor_fail(path, "level '%s' has no IntGrid layer '%s'", json_text(l.level, "identifier"), layer);
		}
		editor_fail(path, "level '%s' has %d IntGrid layers%s", json_text(l.level, "identifier"), count,
			count ? ": say which one (LAYER)" : "");
	}
	g->w = json_int(found, "__cWid", 0);
	g->h = json_int(found, "__cHei", 0);
	g->cell = json_int(found, "__gridSize", 0);
	values = cJSON_GetObjectItemCaseSensitive(found, "intGridCsv");
	if (g->w <= 0 || g->h <= 0 || g->w > SIDE_MAX || g->h > SIDE_MAX || cJSON_GetArraySize(values) != g->w * g->h) {
		editor_fail(path, "layer '%s' has %d values for %dx%d cells", json_text(found, "__identifier"),
			cJSON_GetArraySize(values), g->w, g->h);
	}
	g->values = editor_alloc((size_t)g->w * g->h, sizeof(*g->values));
	cJSON_ArrayForEach(item, values) {
		g->values[n++] = item->valueint;
	}
	cJSON_ArrayForEach(item, cJSON_GetObjectItemCaseSensitive(definition(&l, "layers",
		json_int(found, "layerDefUid", -1)), "intGridValues")) {
		if (*json_text(item, "identifier")) {
			g->names = editor_grow(g->names, (size_t)g->name_count + 1, sizeof(*g->names));
			g->name_values = editor_grow(g->name_values, (size_t)g->name_count + 1, sizeof(*g->name_values));
			g->names[g->name_count] = editor_strdup(json_text(item, "identifier"));
			g->name_values[g->name_count++] = json_int(item, "value", 0);
		}
	}
}

// What a field's type becomes, or -1 for one the table doesn't have.
static int
field_type(const char *type)
{
	static const struct {
		const char *name;
		PropType type;
	} TYPES[] = {
		{ "Int", PROP_INT }, { "Float", PROP_FIX }, { "Bool", PROP_BOOL }, { "Color", PROP_COLOR },
		{ "EntityRef", PROP_OBJECT }, { "String", PROP_STRING }, { "Multilines", PROP_STRING }, { "FilePath", PROP_STRING },
	};

	for (size_t i = 0; i < sizeof(TYPES) / sizeof(TYPES[0]); i++) {
		if (strcmp(type, TYPES[i].name) == 0) {
			return (int)TYPES[i].type;
		}
	}
	return strncmp(type, "LocalEnum.", 10) == 0 || strncmp(type, "ExternEnum.", 11) == 0 ? (int)PROP_STRING : -1;
}

static void
definitions_read(EditorObjects *out, const Level *l)
{
	const cJSON *entity;

	cJSON_ArrayForEach(entity, cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(l->json, "defs"),
		"entities")) {
		const cJSON *field;
		EditorObject *d;

		out->definitions = editor_grow(out->definitions, (size_t)out->definition_count + 1, sizeof(*out->definitions));
		d = &out->definitions[out->definition_count++];
		memset(d, 0, sizeof(*d));
		d->id = editor_strdup("");
		d->name = editor_strdup("");
		d->type = editor_strdup(json_text(entity, "identifier"));
		cJSON_ArrayForEach(field, cJSON_GetObjectItemCaseSensitive(entity, "fieldDefs")) {
			int type = field_type(json_text(field, "__type"));
			if (type >= 0) {
				editor_prop_add(d, json_text(field, "identifier"), (PropType)type, 0, NULL);
			}
		}
	}
}

static void
fields_read(const char *path, EditorObject *o, const cJSON *entity)
{
	const cJSON *item;

	cJSON_ArrayForEach(item, cJSON_GetObjectItemCaseSensitive(entity, "fieldInstances")) {
		const char *name = json_text(item, "__identifier");
		const char *type_name = json_text(item, "__type");
		int type = field_type(type_name);
		const cJSON *value = cJSON_GetObjectItemCaseSensitive(item, "__value");
		uint16_t color = 0;

		// A field that can be null and is: 0, "" or no object, as an object without the field.
		if (type == PROP_INT || type == PROP_FIX) {
			editor_prop_add(o, name, (PropType)type, cJSON_IsNumber(value) ? value->valuedouble : 0, NULL);
		} else if (type == PROP_BOOL) {
			editor_prop_add(o, name, PROP_BOOL, cJSON_IsTrue(value), NULL);
		} else if (type == PROP_COLOR) {
			if (cJSON_IsString(value) && editor_color(value->valuestring, &color)) {
				editor_fail(path, "entity '%s': its field '%s' is no colour", o->type, name);
			}
			editor_prop_add(o, name, PROP_COLOR, color, NULL);
		} else if (type == PROP_OBJECT) {
			editor_prop_add(o, name, PROP_OBJECT, 0, json_text(value, "entityIid"));
		} else if (type == PROP_STRING) {
			editor_prop_add(o, name, PROP_STRING, 0, cJSON_IsString(value) ? value->valuestring : "");
		} else {
			editor_note(path, "entity '%s': its field '%s' isn't in the output: it is a %s", o->type, name, type_name);
		}
	}
}

void
ldtk_objects(EditorObjects *out, const char *path, const char *layer, const char *level)
{
	Level l;
	const cJSON *layers;

	level_load(&l, path, level);
	layers = layers_of(&l);
	definitions_read(out, &l);
	for (int i = cJSON_GetArraySize(layers) - 1; i >= 0; i--) {
		const cJSON *item = cJSON_GetArrayItem(layers, i);
		const cJSON *entity;
		int number;

		if (strcmp(json_text(item, "__type"), "Entities") != 0 ||
		    (layer && strcmp(json_text(item, "__identifier"), layer) != 0)) {
			continue;
		}
		number = editor_layer_add(out, json_text(item, "__identifier"));
		cJSON_ArrayForEach(entity, cJSON_GetObjectItemCaseSensitive(item, "entityInstances")) {
			EditorObject *o = editor_object_add(out);
			const cJSON *px = cJSON_GetObjectItemCaseSensitive(entity, "px");
			const cJSON *pivot = cJSON_GetObjectItemCaseSensitive(entity, "__pivot");

			o->id = editor_strdup(json_text(entity, "iid"));
			o->name = editor_strdup("");
			o->type = editor_strdup(json_text(entity, "__identifier"));
			o->layer = number;
			o->w = json_number(entity, "width", 0);
			o->h = json_number(entity, "height", 0);
			if (cJSON_GetArraySize(px) != 2 || cJSON_GetArraySize(pivot) != 2) {
				editor_fail(path, "entity '%s' has no place", o->type);
			}
			// Its place is its pivot's, from 0 to 1 of its size.
			o->x = cJSON_GetArrayItem(px, 0)->valuedouble - cJSON_GetArrayItem(pivot, 0)->valuedouble * o->w +
				json_number(item, "__pxTotalOffsetX", 0);
			o->y = cJSON_GetArrayItem(px, 1)->valuedouble - cJSON_GetArrayItem(pivot, 1)->valuedouble * o->h +
				json_number(item, "__pxTotalOffsetY", 0);
			fields_read(path, o, entity);
		}
	}
	if (out->layer_count == 0) {
		editor_fail(path, "level '%s' has no Entities layer%s%s", json_text(l.level, "identifier"), layer ? " " : "",
			layer ? layer : "");
	}
}
