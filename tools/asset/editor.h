/**
 *    Name:         editor.h
 *    Description:  What satasset takes from the files of the editors a game is made in (#691): Tiled's maps (tiled.c,
 *                  tiled_xml.c), LDtk's levels (ldtk.c) and Aseprite's sprites (aseprite.c). Each reader gives what
 *                  is here: a picture for satasset's picture formats, and the tables editor_out.c writes.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SATASSET_EDITOR_H
#define SATASSET_EDITOR_H

#include <setjmp.h>
#include <stddef.h>
#include <stdint.h>

// The formats editor_out.c writes.
#define EDITOR_OBJECTS "objects"
#define EDITOR_GRID "grid"
#define EDITOR_ANIMATION "animation"

// The colours an indexed Aseprite sprite's palette has at most: its dots are bytes.
#define EDITOR_COLORS_MAX 256

// A tile layer, a level or a sprite's frames as one picture.
typedef struct {
	int w;
	int h;
	unsigned char *rgba;         // w * h dots, 4 bytes each, rows top to bottom
	int cell_w;                  // the editor's cell in dots, 0 when it has none (Aseprite)
	int cell_h;
	int *tiles;                  // each cell's tile, numbered as the editor does; -1 for none. NULL without cells
	const char **sets;           // each cell's tile set. NULL without cells
	int frame_w;                 // Aseprite: the canvas; the frames are one under another. 0 without frames
	int frame_h;
	int frames;
	unsigned char *indices;      // an indexed sprite's dots, 0 the transparent one. NULL when it isn't indexed
	uint16_t palette[EDITOR_COLORS_MAX]; // its colours, RGB1555
} EditorPicture;

// A custom property (Tiled) or field (LDtk) of an object.
typedef enum {
	PROP_INT,
	PROP_FIX,        // a number with decimals: 16.16
	PROP_BOOL,
	PROP_STRING,
	PROP_COLOR,      // RGB1555
	PROP_OBJECT      // another object: its place in the table
} PropType;

typedef struct {
	char *name;
	PropType type;
	double number;   // PROP_INT, PROP_FIX, PROP_BOOL, and PROP_COLOR's word
	char *text;      // PROP_STRING's text, PROP_OBJECT's id
} EditorProp;

// Written as the generated header's <SYMBOL>_SHAPE_ numbers.
typedef enum {
	SHAPE_BOX,
	SHAPE_POINT,
	SHAPE_ELLIPSE,
	SHAPE_POLYGON,
	SHAPE_POLYLINE,
	SHAPE_COUNT
} EditorShape;

typedef struct {
	char *id;            // the editor's own, for PROP_OBJECT
	char *name;          // "" when it has none
	char *type;          // Tiled's class, LDtk's entity; "" when it has none
	int layer;           // of EditorObjects.layers
	EditorShape shape;
	double x;            // the top left corner, or the point
	double y;
	double w;
	double h;
	double rotation;     // degrees clockwise about the corner
	int tile;            // a Tiled tile object's tile, -1 for none
	int flip;            // its flips: 1 horizontal, 2 vertical
	double *points;      // a polygon's, pairs, from the object's corner
	int point_count;
	EditorProp *props;
	int prop_count;
} EditorObject;

typedef struct {
	EditorObject *objects;
	int count;
	char **layers;
	int layer_count;
	EditorObject *definitions; // LDtk's entity definitions, of which only the type and the properties' types count
	int definition_count;
} EditorObjects;

// A layer of numbers: LDtk's IntGrid, or a Tiled tile layer read as one.
typedef struct {
	int w;
	int h;
	int cell;            // dots a side
	int *values;         // w * h, 0 for an empty cell
	int name_count;
	int *name_values;    // the values the editor has a name for
	char **names;
} EditorGrid;

// A sprite's tag: the frames from..to in a direction (Aseprite's numbers), repeat times or for ever at 0.
typedef enum {
	TAG_FORWARD,
	TAG_REVERSE,
	TAG_PINGPONG,
	TAG_PINGPONG_REVERSE,
	TAG_DIRECTION_COUNT
} EditorDirection;

typedef struct {
	char *name;
	int from;
	int to;
	EditorDirection direction;
	int repeat;
} EditorTag;

typedef struct {
	int frames;
	int *durations;      // each frame's milliseconds
	EditorTag *tags;
	int tag_count;
} EditorAnimation;

// 1 when path's extension is one of these editors'.
int editor_is(const char *path);
int editor_is_tiled(const char *path);
int editor_is_ldtk(const char *path);
int editor_is_aseprite(const char *path);

// The file as a picture. layer (a tile layer's name, NULL for every visible one, the lower ones first) and level (an
// LDtk level's name, NULL when the file has one) say which part of it. Like everything below, it prints why and ends the
// program with 1 when it can't.
void editor_picture_load(EditorPicture *p, const char *path, const char *layer, const char *level);

// " (tile 5 of 'terrain')": what the editor has at the picture's dot (x, y), "" when nothing or it isn't an editor's.
void editor_where(const EditorPicture *p, int x, int y, char *out, size_t size);

// satasset's main hands the three formats above over whole, with its own arguments. Returns the exit code.
int editor_main(int argc, char **argv);

// The readers'.
void tiled_picture(EditorPicture *p, const char *path, const char *layer);
void tiled_objects(EditorObjects *o, const char *path, const char *layer);
void tiled_grid(EditorGrid *g, const char *path, const char *layer);
void ldtk_picture(EditorPicture *p, const char *path, const char *layer, const char *level);
void ldtk_objects(EditorObjects *o, const char *path, const char *layer, const char *level);
void ldtk_grid(EditorGrid *g, const char *path, const char *layer, const char *level);
void aseprite_picture(EditorPicture *p, const char *path);
void aseprite_animation(EditorAnimation *a, const char *path);

// Tiled's XML (.tmx, .tsx) as the JSON the same map is in .tmj and .tsj.
struct cJSON *tiled_xml_parse(const char *path, const char *text, size_t size);

// What the readers share (editor.c).

// Prints "satasset: <path>: <why>" and ends the program with 1.
#if defined(__GNUC__) || defined(__clang__)
__attribute__((noreturn, format(printf, 2, 3)))
#elif defined(_MSC_VER)
__declspec(noreturn)
#endif
void editor_fail(const char *path, const char *format, ...);
// Where editor_fail goes in place of ending the program, for one that goes on after a file it can't read (tools/model,
// #1049); NULL, which it is by default, to end it.
extern jmp_buf *editor_escape;
// Prints "satasset: <path>: note: <what>" on stdout: something of the file the output doesn't have.
void editor_note(const char *path, const char *format, ...);
// Zeroed memory: count of size bytes, at least one byte.
void *editor_alloc(size_t count, size_t size);
void *editor_grow(void *old, size_t count, size_t size);
char *editor_strdup(const char *s);
// The file's bytes and a 0 after them. It is one more file the output depends on.
char *editor_read(const char *path, size_t *size);
// name as path's file says it: from path's folder, unless it is absolute.
char *editor_beside(const char *path, const char *name);
struct cJSON *editor_json(const char *path);
// A member's number, or the default; its text, or "".
double json_number(const struct cJSON *item, const char *name, double otherwise);
// The number as an int: 32-bit ends for one past them.
int json_int(const struct cJSON *item, const char *name, int otherwise);
const char *json_text(const struct cJSON *item, const char *name);
int json_true(const struct cJSON *item, const char *name, int otherwise);
// "#rrggbb" or "#aarrggbb" as the RGB1555 word.
int editor_color(const char *text, uint16_t *word);
void editor_prop_add(EditorObject *o, const char *name, PropType type, double number, const char *text);
EditorObject *editor_object_add(EditorObjects *o);
int editor_layer_add(EditorObjects *o, const char *name);

// A picture file read whole, once.
typedef struct {
	char *path;
	int w;
	int h;
	unsigned char *rgba;
} EditorImage;

const EditorImage *editor_image(const char *path);

// Copies a w x h tile of an image at (sx, sy) over the picture's dots at (x, y), but for its transparent dots, once
// flipped: diagonal first (x and y change places), then horizontal, then vertical, Tiled's order. Dots outside the
// picture are dropped.
#define FLIP_H 1
#define FLIP_V 2
#define FLIP_D 4
void editor_tile_draw(EditorPicture *p, const EditorImage *image, int sx, int sy, int w, int h, int x, int y, int flip);

// The files read so far, for a depfile: one make rule for the output.
void editor_deps_write(const char *depfile, const char *output);

#endif
