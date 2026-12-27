/**
 *    Name:         editor.c
 *    Description:  What satasset's readers of Tiled, LDtk and Aseprite share (#691, editor.h): files, JSON, pictures
 *                  and the messages.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#include <ctype.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "editor.h"
#include "pixel.h"
#include "stb_image.h"

// The files read (editor_read, editor_image), for the depfile.
static char **deps;
static int dep_count;
// The pictures read: a tile set's is asked for once a tile.
static EditorImage **images;
static int image_count;

jmp_buf *editor_escape;

void
editor_fail(const char *path, const char *format, ...)
{
	va_list args;

	fprintf(stderr, "satasset: %s: ", path);
	va_start(args, format);
	vfprintf(stderr, format, args);
	va_end(args);
	fprintf(stderr, "\n");
	if (editor_escape) {
		longjmp(*editor_escape, 1);
	}
	exit(1);
}

void
editor_note(const char *path, const char *format, ...)
{
	va_list args;

	printf("satasset: %s: note: ", path);
	va_start(args, format);
	vprintf(format, args);
	va_end(args);
	printf("\n");
}

void *
editor_alloc(size_t count, size_t size)
{
	void *p = calloc(count ? count : 1, size);

	if (!p) {
		fprintf(stderr, "satasset: out of memory\n");
		exit(1);
	}
	return p;
}

void *
editor_grow(void *old, size_t count, size_t size)
{
	void *p = realloc(old, count * size);

	if (!p) {
		fprintf(stderr, "satasset: out of memory\n");
		exit(1);
	}
	return p;
}

char *
editor_strdup(const char *s)
{
	char *copy = editor_alloc(strlen(s) + 1, 1);

	strcpy(copy, s);
	return copy;
}

static void
dep_add(const char *path)
{
	deps = editor_grow(deps, (size_t)dep_count + 1, sizeof(*deps));
	deps[dep_count++] = editor_strdup(path);
}

char *
editor_read(const char *path, size_t *size)
{
	FILE *f = fopen(path, "rb");
	size_t used = 0;
	size_t room = 1 << 16;
	char *data;

	if (!f) {
		editor_fail(path, "cannot open");
	}
	data = editor_alloc(room, 1);
	for (;;) {
		size_t n = fread(data + used, 1, room - used - 1, f);
		used += n;
		if (n == 0) {
			break;
		}
		if (room - used - 1 == 0) {
			room *= 2;
			data = editor_grow(data, room, 1);
		}
	}
	if (ferror(f)) {
		editor_fail(path, "cannot read");
	}
	fclose(f);
	data[used] = '\0';
	if (size) {
		*size = used;
	}
	dep_add(path);
	return data;
}

static int
is_separator(char c)
{
	return c == '/' || c == '\\';
}

char *
editor_beside(const char *path, const char *name)
{
	size_t folder = strlen(path);
	char *out;

	if (is_separator(name[0]) || (isalpha((unsigned char)name[0]) && name[1] == ':')) {
		return editor_strdup(name);
	}
	while (folder > 0 && !is_separator(path[folder - 1])) {
		folder--;
	}
	out = editor_alloc(folder + strlen(name) + 1, 1);
	memcpy(out, path, folder);
	strcpy(out + folder, name);
	return out;
}

cJSON *
editor_json(const char *path)
{
	size_t size = 0;
	char *text = editor_read(path, &size);
	cJSON *root = cJSON_ParseWithLength(text, size);

	if (!root) {
		editor_fail(path, "not well-formed JSON");
	}
	free(text);
	return root;
}

double
json_number(const cJSON *item, const char *name, double otherwise)
{
	const cJSON *v = cJSON_GetObjectItemCaseSensitive(item, name);

	return cJSON_IsNumber(v) ? v->valuedouble : otherwise;
}

int
json_int(const cJSON *item, const char *name, int otherwise)
{
	double v = json_number(item, name, otherwise);

	return v >= INT_MAX ? INT_MAX : v <= -INT_MAX ? -INT_MAX : (int)v;
}

const char *
json_text(const cJSON *item, const char *name)
{
	const cJSON *v = cJSON_GetObjectItemCaseSensitive(item, name);

	return (cJSON_IsString(v) && v->valuestring) ? v->valuestring : "";
}

int
json_true(const cJSON *item, const char *name, int otherwise)
{
	const cJSON *v = cJSON_GetObjectItemCaseSensitive(item, name);

	return cJSON_IsBool(v) ? cJSON_IsTrue(v) : otherwise;
}

int
editor_color(const char *text, uint16_t *word)
{
	unsigned long value;
	char *end;
	size_t digits;

	if (*text == '#') {
		text++;
	}
	digits = strlen(text);
	value = strtoul(text, &end, 16);
	if ((digits != 6 && digits != 8) || *end != '\0') {
		return 1;
	}
	*word = rgb1555_word((unsigned char)(value >> 16), (unsigned char)(value >> 8), (unsigned char)value,
		(digits == 8) ? (unsigned char)(value >> 24) : 0xFF);
	return 0;
}

void
editor_prop_add(EditorObject *o, const char *name, PropType type, double number, const char *text)
{
	EditorProp *p;

	o->props = editor_grow(o->props, (size_t)o->prop_count + 1, sizeof(*o->props));
	p = &o->props[o->prop_count++];
	p->name = editor_strdup(name);
	p->type = type;
	p->number = number;
	p->text = editor_strdup(text ? text : "");
}

EditorObject *
editor_object_add(EditorObjects *o)
{
	EditorObject *n;

	o->objects = editor_grow(o->objects, (size_t)o->count + 1, sizeof(*o->objects));
	n = &o->objects[o->count++];
	memset(n, 0, sizeof(*n));
	n->tile = -1;
	return n;
}

int
editor_layer_add(EditorObjects *o, const char *name)
{
	o->layers = editor_grow(o->layers, (size_t)o->layer_count + 1, sizeof(*o->layers));
	o->layers[o->layer_count] = editor_strdup(name);
	return o->layer_count++;
}

const EditorImage *
editor_image(const char *path)
{
	EditorImage *image;
	int channels = 0;

	for (int i = 0; i < image_count; i++) {
		if (strcmp(images[i]->path, path) == 0) {
			return images[i];
		}
	}
	image = editor_alloc(1, sizeof(*image));
	image->path = editor_strdup(path);
	image->rgba = stbi_load(path, &image->w, &image->h, &channels, RGBA_CHANNELS);
	if (!image->rgba) {
		editor_fail(path, "%s", stbi_failure_reason());
	}
	dep_add(path);
	images = editor_grow(images, (size_t)image_count + 1, sizeof(*images));
	images[image_count++] = image;
	return image;
}

void
editor_tile_draw(EditorPicture *p, const EditorImage *image, int sx, int sy, int w, int h, int x, int y, int flip)
{
	for (int dy = 0; dy < h; dy++) {
		for (int dx = 0; dx < w; dx++) {
			// Back from the drawn dot to the tile's: the last flip undone first.
			int ty = (flip & FLIP_V) ? h - 1 - dy : dy;
			int tx = (flip & FLIP_H) ? w - 1 - dx : dx;
			const unsigned char *from;

			if (flip & FLIP_D) {
				int t = tx;
				tx = ty;
				ty = t;
			}
			if (x + dx < 0 || x + dx >= p->w || y + dy < 0 || y + dy >= p->h) {
				continue;
			}
			from = image->rgba + ((size_t)(sy + ty) * image->w + sx + tx) * RGBA_CHANNELS;
			if (from[3] >= ALPHA_OPAQUE) {
				memcpy(p->rgba + ((size_t)(y + dy) * p->w + x + dx) * RGBA_CHANNELS, from, RGBA_CHANNELS);
			}
		}
	}
}

// A path as a make rule takes it, model.c's: forward slashes, a space or a '#' behind a backslash, a '$' twice.
static void
write_dep(FILE *f, const char *path)
{
	for (; *path; path++) {
		if (*path == '\\') {
			fputc('/', f);
			continue;
		}
		if (*path == ' ' || *path == '#') {
			fputc('\\', f);
		} else if (*path == '$') {
			fputc('$', f);
		}
		fputc(*path, f);
	}
}

void
editor_deps_write(const char *depfile, const char *output)
{
	FILE *f = fopen(depfile, "wb");

	if (!f) {
		editor_fail(depfile, "cannot write");
	}
	write_dep(f, output);
	fputc(':', f);
	for (int i = 0; i < dep_count; i++) {
		fprintf(f, " \\\n  ");
		write_dep(f, deps[i]);
	}
	fputc('\n', f);
	if (fclose(f) != 0) {
		editor_fail(depfile, "cannot write");
	}
}

static int
has_extension(const char *path, const char *extension)
{
	size_t length = strlen(path);
	size_t size = strlen(extension);

	if (length < size) {
		return 0;
	}
	for (size_t i = 0; i < size; i++) {
		if (tolower((unsigned char)path[length - size + i]) != extension[i]) {
			return 0;
		}
	}
	return 1;
}

int
editor_is_tiled(const char *path)
{
	return has_extension(path, ".tmj") || has_extension(path, ".tmx");
}

int
editor_is_ldtk(const char *path)
{
	return has_extension(path, ".ldtk");
}

int
editor_is_aseprite(const char *path)
{
	return has_extension(path, ".ase") || has_extension(path, ".aseprite");
}

int
editor_is(const char *path)
{
	return editor_is_tiled(path) || editor_is_ldtk(path) || editor_is_aseprite(path);
}

void
editor_picture_load(EditorPicture *p, const char *path, const char *layer, const char *level)
{
	memset(p, 0, sizeof(*p));
	if (level && !editor_is_ldtk(path)) {
		editor_fail(path, "--level is for an LDtk file");
	}
	if (editor_is_tiled(path)) {
		tiled_picture(p, path, layer);
	} else if (editor_is_ldtk(path)) {
		ldtk_picture(p, path, layer, level);
	} else if (layer) {
		editor_fail(path, "--layer is for a Tiled map or an LDtk level");
	} else {
		aseprite_picture(p, path);
	}
}

void
editor_where(const EditorPicture *p, int x, int y, char *out, size_t size)
{
	int cell;

	out[0] = '\0';
	if (!p->tiles) {
		return;
	}
	cell = y / p->cell_h * (p->w / p->cell_w) + x / p->cell_w;
	if (p->tiles[cell] >= 0) {
		snprintf(out, size, " (tile %d of '%s')", p->tiles[cell], p->sets[cell]);
	}
}
