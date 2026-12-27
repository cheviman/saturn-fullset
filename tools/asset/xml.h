/**
 *    Name:         xml.h
 *    Description:  An XML file as a tree of its elements, for Tiled's maps (tiled_xml.c) and COLLADA's models (dae.c): elements,
 *                  attributes, text, comments, CDATA, a declaration and a DOCTYPE, the five named entities and the numeric
 *                  ones. Any other entity is refused, so nothing outside the file is ever read, and so is an element
 *                  more than 64 deep.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SATASSET_XML_H
#define SATASSET_XML_H

#include <stddef.h>

typedef struct XmlElement XmlElement;
struct XmlElement {
	char *name;
	int line;             // where it starts in the file
	char **names;        // its attributes
	char **values;
	int attributes;
	char *text;          // its text, every piece of it one after another
	size_t text_size;
	XmlElement **children;
	int child_count;
};

// The one element of a file, size bytes of text. What isn't XML ends satasset with a message that names path and the line.
XmlElement *xml_parse(const char *path, const char *text, size_t size);

// An attribute's value, NULL when the element has none of that name.
const char *xml_attribute(const XmlElement *e, const char *name);

void xml_free(XmlElement *e);

#endif
