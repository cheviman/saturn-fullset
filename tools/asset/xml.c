/**
 *    Name:         xml.c
 *    Description:  The XML satasset's readers take (xml.h). It was tiled_xml.c's (#691), and COLLADA's reader takes it too
 *                  (#1047).
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 */

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include "chars.h"
#include "editor.h"
#include "xml.h"

// Elements inside one another: a map's groups can nest, a file that nests more isn't one of Tiled's.
#define DEPTH_MAX 64

typedef struct {
	const char *path;
	const char *start;
	const char *p;
	const char *end;
	const char *counted;   // up to where line has the lines
	int line;
} Reader;

// The line r->p is in, counted on from the last one asked for: a file's elements are read in order.
static int
line_of(Reader *r)
{
	for (; r->counted < r->p; r->counted++) {
		r->line += *r->counted == '\n';
	}
	return r->line;
}

static void
xml_fail(Reader *r, const char *why)
{
	editor_fail(r->path, "line %d: %s", line_of(r), why);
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
text_append(XmlElement *e, const char *text, size_t size)
{
	e->text = editor_grow(e->text, e->text_size + size + 1, 1);
	memcpy(e->text + e->text_size, text, size);
	e->text_size += size;
	e->text[e->text_size] = '\0';
}

// The element at r->p, which is at its '<'.
static XmlElement *
element_read(Reader *r, int depth)
{
	XmlElement *e = editor_alloc(1, sizeof(*e));

	if (depth > DEPTH_MAX) {
		xml_fail(r, "elements too deep");
	}
	e->line = line_of(r);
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

const char *
xml_attribute(const XmlElement *e, const char *name)
{
	for (int i = 0; i < e->attributes; i++) {
		if (strcmp(e->names[i], name) == 0) {
			return e->values[i];
		}
	}
	return NULL;
}

XmlElement *
xml_parse(const char *path, const char *text, size_t size)
{
	Reader r = { path, text, text, text + size, text, 1 };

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
	return element_read(&r, 0);
}

void
xml_free(XmlElement *e)
{
	for (int i = 0; i < e->attributes; i++) {
		free(e->names[i]);
		free(e->values[i]);
	}
	for (int i = 0; i < e->child_count; i++) {
		xml_free(e->children[i]);
	}
	free(e->names);
	free(e->values);
	free(e->children);
	free(e->text);
	free(e->name);
	free(e);
}
