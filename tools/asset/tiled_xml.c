/**
 *    Name:         tiled_xml.c
 *    Description:  Tiled's XML files (.tmx, .tsx) as the JSON Tiled writes for the same map or tile set (#691), so
 *                  tiled.c reads one form. Written from "TMX Map Format" and "JSON Map Format" of Tiled's manual. The
 *                  XML read is what those files have: elements, attributes, text, comments, CDATA, a declaration and a
 *                  DOCTYPE, the five named entities and the numeric ones.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "chars.h"
#include "editor.h"

// Elements inside one another: a map's groups can nest, a file that nests more isn't one of Tiled's.
#define DEPTH_MAX 64

typedef struct Element Element;
struct Element {
	char *name;
	char **names;        // its attributes
	char **values;
	int attributes;
	char *text;          // its text, every piece of it one after another
	size_t text_size;
	Element **children;
	int child_count;
};

typedef struct {
	const char *path;
	const char *start;
	const char *p;
	const char *end;
} Reader;

static void
xml_fail(const Reader *r, const char *why)
{
	int line = 1;

	for (const char *p = r->start; p < r->p; p++) {
		line += *p == '\n';
	}
	editor_fail(r->path, "line %d: %s", line, why);
}

static int
at(const Reader *r, const char *text)
{
	size_t size = strlen(text);

	return (size_t)(r->end - r->p) >= size && memcmp(r->p, text, size) == 0;
}

static void
skip_past(Reader *r, const char *text)
{
	while (r->p < r->end && !at(r, text)) {
		r->p++;
	}
	if (r->p >= r->end) {
		xml_fail(r, "the file ends inside a comment or a declaration");
	}
	r->p += strlen(text);
}

static void
skip_space(Reader *r)
{
	while (r->p < r->end && isspace((unsigned char)*r->p)) {
		r->p++;
	}
}

static int
is_name(char c)
{
	return isalnum((unsigned char)c) || c == '_' || c == '-' || c == ':' || c == '.' || (unsigned char)c >= 0x80;
}

static char *
name_read(Reader *r)
{
	const char *from = r->p;
	char *name;

	while (r->p < r->end && is_name(*r->p)) {
		r->p++;
	}
	if (r->p == from) {
		xml_fail(r, "a name is expected");
	}
	name = editor_alloc((size_t)(r->p - from) + 1, 1);
	memcpy(name, from, (size_t)(r->p - from));
	return name;
}

// The text up to stop, its entities resolved.
static char *
text_read(Reader *r, char stop, size_t *size)
{
	static const struct {
		const char *name;
		char c;
	} NAMED[] = { { "&lt;", '<' }, { "&gt;", '>' }, { "&amp;", '&' }, { "&quot;", '"' }, { "&apos;", '\'' } };
	const char *from = r->p;
	const char *to = from;
	char *out;
	size_t n = 0;

	while (to < r->end && *to != stop) {
		to++;
	}
	// An entity is longer than the UTF-8 it stands for.
	out = editor_alloc((size_t)(to - from) + UTF8_ENCODED_MAX + 1, 1);
	while (r->p < to) {
		if (*r->p != '&') {
			out[n++] = *r->p++;
			continue;
		}
		if (at(r, "&#")) {
			int hex = r->p + 2 < to && r->p[2] == 'x';
			char *after;
			unsigned long point = strtoul(r->p + (hex ? 3 : 2), &after, hex ? 16 : 10);
			if (after >= to || *after != ';' || point == 0 || point > 0x10FFFF) {
				xml_fail(r, "a numeric entity that is no character");
			}
			n += (size_t)utf8_encode((uint32_t)point, out + n);
			r->p = after + 1;
			continue;
		}
		size_t i = 0;
		while (i < sizeof(NAMED) / sizeof(NAMED[0]) && !at(r, NAMED[i].name)) {
			i++;
		}
		if (i == sizeof(NAMED) / sizeof(NAMED[0])) {
			xml_fail(r, "an entity that isn't one of XML's");
		}
		out[n++] = NAMED[i].c;
		r->p += strlen(NAMED[i].name);
	}
	if (size) {
		*size = n;
	}
	return out;
}

static void
text_append(Element *e, const char *text, size_t size)
{
	e->text = editor_grow(e->text, e->text_size + size + 1, 1);
	memcpy(e->text + e->text_size, text, size);
	e->text_size += size;
	e->text[e->text_size] = '\0';
}

// The element at r->p, which is at its '<'.
static Element *
element_read(Reader *r, int depth)
{
	Element *e = editor_alloc(1, sizeof(*e));

	if (depth > DEPTH_MAX) {
		xml_fail(r, "elements too deep");
	}
	r->p++;
	e->name = name_read(r);
	for (;;) {
		char quote;

		skip_space(r);
		if (at(r, "/>")) {
			r->p += 2;
			return e;
		}
		if (at(r, ">")) {
			r->p++;
			break;
		}
		e->names = editor_grow(e->names, (size_t)e->attributes + 1, sizeof(*e->names));
		e->values = editor_grow(e->values, (size_t)e->attributes + 1, sizeof(*e->values));
		e->names[e->attributes] = name_read(r);
		skip_space(r);
		if (!at(r, "=")) {
			xml_fail(r, "an attribute with no value");
		}
		r->p++;
		skip_space(r);
		quote = r->p < r->end ? *r->p : '\0';
		if (quote != '"' && quote != '\'') {
			xml_fail(r, "an attribute's value with no quotes");
		}
		r->p++;
		e->values[e->attributes++] = text_read(r, quote, NULL);
		if (r->p >= r->end) {
			xml_fail(r, "the file ends inside an attribute");
		}
		r->p++;
	}
	for (;;) {
		if (r->p >= r->end) {
			xml_fail(r, "the file ends inside an element");
		}
		if (at(r, "</")) {
			char *name;

			r->p += 2;
			name = name_read(r);
			if (strcmp(name, e->name) != 0) {
				xml_fail(r, "an element closed by another's end");
			}
			free(name);
			skip_space(r);
			if (!at(r, ">")) {
				xml_fail(r, "an end tag with no '>'");
			}
			r->p++;
			return e;
		}
		if (at(r, "<!--")) {
			skip_past(r, "-->");
		} else if (at(r, "<![CDATA[")) {
			const char *from = r->p + 9;
			skip_past(r, "]]>");
			text_append(e, from, (size_t)(r->p - 3 - from));
		} else if (at(r, "<?")) {
			skip_past(r, "?>");
		} else if (at(r, "<")) {
			e->children = editor_grow(e->children, (size_t)e->child_count + 1, sizeof(*e->children));
			e->children[e->child_count++] = element_read(r, depth + 1);
		} else {
			size_t size = 0;
			char *text = text_read(r, '<', &size);
			text_append(e, text, size);
			free(text);
		}
	}
}

static const char *
attribute(const Element *e, const char *name)
{
	for (int i = 0; i < e->attributes; i++) {
		if (strcmp(e->names[i], name) == 0) {
			return e->values[i];
		}
	}
	return NULL;
}

static int
is_one_of(const char *name, const char *const *names)
{
	for (; *names; names++) {
		if (strcmp(name, *names) == 0) {
			return 1;
		}
	}
	return 0;
}

// The attributes, each under its own name: a number, a boolean or a text, as the JSON has it.
static void
attributes_copy(const Element *e, cJSON *to)
{
	static const char *const NUMBERS[] = { "width", "height", "tilewidth", "tileheight", "firstgid", "spacing", "margin",
		"tilecount", "columns", "id", "gid", "x", "y", "rotation", "opacity", "offsetx", "offsety", NULL };
	static const char *const BOOLEANS[] = { "infinite", "visible", NULL };

	for (int i = 0; i < e->attributes; i++) {
		const char *name = e->names[i];
		const char *value = e->values[i];

		if (is_one_of(name, NUMBERS)) {
			cJSON_AddNumberToObject(to, name, strtod(value, NULL));
		} else if (is_one_of(name, BOOLEANS)) {
			cJSON_AddBoolToObject(to, name, strcmp(value, "0") != 0 && strcmp(value, "false") != 0);
		} else {
			cJSON_AddStringToObject(to, name, value);
		}
	}
}

static cJSON *
array_of(cJSON *object, const char *name)
{
	cJSON *array = cJSON_GetObjectItemCaseSensitive(object, name);

	return array ? array : cJSON_AddArrayToObject(object, name);
}

static void
properties_convert(const Element *e, cJSON *to)
{
	for (int i = 0; i < e->child_count; i++) {
		const Element *p = e->children[i];
		cJSON *item = cJSON_CreateObject();
		const char *type = attribute(p, "type");
		const char *value = attribute(p, "value");
		const char *name = attribute(p, "name");

		type = type ? type : "string";
		// A text of more than a line is the element's own text.
		value = value ? value : p->text ? p->text : "";
		cJSON_AddStringToObject(item, "name", name ? name : "");
		cJSON_AddStringToObject(item, "type", type);
		if (strcmp(type, "int") == 0 || strcmp(type, "float") == 0 || strcmp(type, "object") == 0) {
			cJSON_AddNumberToObject(item, "value", strtod(value, NULL));
		} else if (strcmp(type, "bool") == 0) {
			cJSON_AddBoolToObject(item, "value", strcmp(value, "true") == 0);
		} else {
			cJSON_AddStringToObject(item, "value", value);
		}
		cJSON_AddItemToArray(array_of(to, "properties"), item);
	}
}

// <polygon points="0,0 16,8 ...">
static void
points_convert(const Element *e, cJSON *to)
{
	cJSON *points = cJSON_AddArrayToObject(to, e->name);
	const char *p = attribute(e, "points");

	while (p && *p) {
		char *end;
		double x = strtod(p, &end);
		cJSON *point;

		if (end == p || *end != ',') {
			break;
		}
		p = end + 1;
		point = cJSON_CreateObject();
		cJSON_AddNumberToObject(point, "x", x);
		cJSON_AddNumberToObject(point, "y", strtod(p, &end));
		cJSON_AddItemToArray(points, point);
		for (p = end; *p == ' '; p++) {
		}
	}
}

static void
data_convert(const Element *e, cJSON *to)
{
	const char *encoding = attribute(e, "encoding");
	const char *compression = attribute(e, "compression");

	if (encoding && strcmp(encoding, "base64") == 0) {
		char *text = editor_alloc(e->text_size + 1, 1);
		size_t n = 0;

		for (size_t i = 0; i < e->text_size; i++) {
			if (!isspace((unsigned char)e->text[i])) {
				text[n++] = e->text[i];
			}
		}
		cJSON_AddStringToObject(to, "encoding", "base64");
		cJSON_AddStringToObject(to, "compression", compression ? compression : "");
		cJSON_AddStringToObject(to, "data", text);
		free(text);
		return;
	}

	cJSON *data = cJSON_AddArrayToObject(to, "data");
	if (encoding) {
		const char *p = e->text ? e->text : "";
		while (*p) {
			char *end;
			double gid = strtod(p, &end);
			if (end == p) {
				p++;
				continue;
			}
			cJSON_AddItemToArray(data, cJSON_CreateNumber(gid));
			p = end;
		}
	} else {
		for (int i = 0; i < e->child_count; i++) {
			const char *gid = attribute(e->children[i], "gid");
			cJSON_AddItemToArray(data, cJSON_CreateNumber(gid ? strtod(gid, NULL) : 0));
		}
	}
}

static cJSON *element_convert(const Element *e);

static void
children_convert(const Element *e, cJSON *to)
{
	static const char *const LAYERS[] = { "layer", "objectgroup", "group", "imagelayer", NULL };

	for (int i = 0; i < e->child_count; i++) {
		const Element *c = e->children[i];

		if (strcmp(c->name, "properties") == 0) {
			properties_convert(c, to);
		} else if (strcmp(c->name, "tileset") == 0) {
			cJSON_AddItemToArray(array_of(to, "tilesets"), element_convert(c));
		} else if (strcmp(e->name, "tileset") == 0 && strcmp(c->name, "tile") == 0) {
			cJSON_AddItemToArray(array_of(to, "tiles"), element_convert(c));
		} else if (strcmp(e->name, "tile") != 0 && is_one_of(c->name, LAYERS)) {
			cJSON *layer = element_convert(c);
			cJSON_AddStringToObject(layer, "type", strcmp(c->name, "layer") == 0 ? "tilelayer" : c->name);
			cJSON_AddItemToArray(array_of(to, "layers"), layer);
		} else if (strcmp(c->name, "object") == 0) {
			cJSON_AddItemToArray(array_of(to, "objects"), element_convert(c));
		} else if (strcmp(c->name, "data") == 0) {
			data_convert(c, to);
		} else if (strcmp(c->name, "image") == 0) {
			const char *source = attribute(c, "source");
			const char *trans = attribute(c, "trans");
			cJSON_AddStringToObject(to, "image", source ? source : "");
			if (trans) {
				cJSON_AddStringToObject(to, "transparentcolor", trans);
			}
		} else if (strcmp(c->name, "point") == 0 || strcmp(c->name, "ellipse") == 0) {
			cJSON_AddBoolToObject(to, c->name, 1);
		} else if (strcmp(c->name, "polygon") == 0 || strcmp(c->name, "polyline") == 0) {
			points_convert(c, to);
		} else if (strcmp(c->name, "text") == 0) {
			cJSON *text = cJSON_AddObjectToObject(to, "text");
			cJSON_AddStringToObject(text, "text", c->text ? c->text : "");
		}
	}
}

static cJSON *
element_convert(const Element *e)
{
	cJSON *to = cJSON_CreateObject();

	attributes_copy(e, to);
	children_convert(e, to);
	return to;
}

cJSON *
tiled_xml_parse(const char *path, const char *text, size_t size)
{
	Reader r = { path, text, text, text + size };

	// The byte order mark, the declaration, comments and the DOCTYPE before the one element.
	if (at(&r, "\xEF\xBB\xBF")) {
		r.p += 3;
	}
	for (;;) {
		skip_space(&r);
		if (at(&r, "<?")) {
			skip_past(&r, "?>");
		} else if (at(&r, "<!--")) {
			skip_past(&r, "-->");
		} else if (at(&r, "<!")) {
			skip_past(&r, ">");
		} else {
			break;
		}
	}
	if (!at(&r, "<")) {
		xml_fail(&r, "not XML");
	}
	return element_convert(element_read(&r, 0));
}
