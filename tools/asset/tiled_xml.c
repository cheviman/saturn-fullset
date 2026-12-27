/**
 *    Name:         tiled_xml.c
 *    Description:  Tiled's XML files (.tmx, .tsx) as the JSON Tiled writes for the same map or tile set (#691), so
 *                  tiled.c reads one form. Written from "TMX Map Format" and "JSON Map Format" of Tiled's manual. xml.c
 *                  reads the XML.
 *    Version:      0.1.1
 *    Created:      24-12-2026
 *    Modified:     26-12-2026 (0.1.1: the XML's own reader in xml.c, #1047)
 *    Author:       Sebastian Toyos
 */

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "editor.h"
#include "xml.h"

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
attributes_copy(const XmlElement *e, cJSON *to)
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
properties_convert(const XmlElement *e, cJSON *to)
{
	for (int i = 0; i < e->child_count; i++) {
		const XmlElement *p = e->children[i];
		cJSON *item = cJSON_CreateObject();
		const char *type = xml_attribute(p, "type");
		const char *value = xml_attribute(p, "value");
		const char *name = xml_attribute(p, "name");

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
points_convert(const XmlElement *e, cJSON *to)
{
	cJSON *points = cJSON_AddArrayToObject(to, e->name);
	const char *p = xml_attribute(e, "points");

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
data_convert(const XmlElement *e, cJSON *to)
{
	const char *encoding = xml_attribute(e, "encoding");
	const char *compression = xml_attribute(e, "compression");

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
			const char *gid = xml_attribute(e->children[i], "gid");
			cJSON_AddItemToArray(data, cJSON_CreateNumber(gid ? strtod(gid, NULL) : 0));
		}
	}
}

static cJSON *element_convert(const XmlElement *e);

static void
children_convert(const XmlElement *e, cJSON *to)
{
	static const char *const LAYERS[] = { "layer", "objectgroup", "group", "imagelayer", NULL };

	for (int i = 0; i < e->child_count; i++) {
		const XmlElement *c = e->children[i];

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
			const char *source = xml_attribute(c, "source");
			const char *trans = xml_attribute(c, "trans");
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
element_convert(const XmlElement *e)
{
	cJSON *to = cJSON_CreateObject();

	attributes_copy(e, to);
	children_convert(e, to);
	return to;
}

cJSON *
tiled_xml_parse(const char *path, const char *text, size_t size)
{
	return element_convert(xml_parse(path, text, size));
}
