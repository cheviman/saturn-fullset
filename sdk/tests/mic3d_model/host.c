/**
 *    Name:         host.c
 *    Description:  libmic3d's model_draw on the PC (#586), for sdk/tests/mic3d_model.py: reads models and their
 *                  options from stdin, draws each into a list of its own, and prints the points placed and every
 *                  command written, word by word, for the script to compare with what mic3d/model_draw.h's arithmetic
 *                  gives
 *    Version:      0.6.0
 *    Created:      09-12-2026
 *    Modified:     25-12-2026 (0.6.0: each model drawn again in parts and rows, and whether its points are far out, #1044)
 *                  25-12-2026 (0.5.0: a lit texture's Gouraud tables, #508, a depth cue's last key, #626,
 *                  and a point's least z, #386)
 *                  24-12-2026 (0.4.0: the points' normals and the faces' Gouraud tables, #933)
 *                  22-12-2026 (0.3.0: the matrix's rotation given transposed, #670)
 *                  15-12-2026 (0.2.0: the limits' options, near_whole, near_clip_fraction and near_clip_window,
 *                  #543, #545)
 *                  09-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The records are laid out here as no other program lays them out, so that model_draw reads them only where
 *    their layout says: a face record of FACE_BYTES with a model_face_t at its start, an attribute record of
 *    ATTRIBUTE_BYTES with its fields at the offsets below and the option bits in other places than bit 0, a
 *    texture record of TEXTURE_BYTES with its two words after a pad word. A command's words start as the pattern
 *    COMMAND_BASE + COMMAND_STEP * n + w, so a word model_draw doesn't write shows as it was.
 *
 *    stdin, one model after another (numbers in decimal):
 *        matrix r00 r01 r02 r10 r11 r12 r20 r21 r22 tx ty tz
 *        transposed t        (model_view_t's rotation_transposed: r is then the rotation's columns)
 *        view projection distance whole cull near near_clip_shift far least_z
 *        limits near_whole near_clip_fraction window_given left top right bottom
 *        light given x y z tables    (tables: model_view_t's light_tables)
 *        cue given near range_log2 levels_log2 table last_key_top
 *        gouraud given x y z first       (the colour of level i is GOURAUD_COLOR + i)
 *        stride own          (own 0: every face takes the first attribute record)
 *        points n            then n lines: x y z, and with gouraud given its normal's nx ny nz
 *        faces n             then n lines: nx ny nz a b c d
 *        attributes n        then n lines: plane options texture pmod colr grda ctrl
 *        textures n          then n lines: srca size
 *        draw
 *    stdout, for each model:
 *        P k vx vy vz x y    each point placed (vx, vy, vz 8 hex digits, x and y 4)
 *        C key w0 ... w15 puts   each command taken, in order, and how many times put was called on it
 *        G count w0 ...      with gouraud given: the tables model_draw counts and the words of all GOURAUD_TABLES
 *        F f                 model_points_place's return: some point may be MODEL_PLACED_REACH out or more
 *        S n                 the model drawn again in parts of PART_FACES faces and PART_POINTS points, with a row of
 *                            places for each (model_list_t's next and row): the words, keys and puts that differ, and
 *                            the numbers written that aren't the row's
 *        end
 */

#include <inttypes.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <mic3d/model_draw.h>

#define POINTS_MAX		64
#define FACES_MAX		64
#define TEXTURES_MAX		16
#define COMMANDS_MAX		FACES_MAX
#define COMMAND_WORDS		16
#define COMMAND_BASE		0xA000
#define COMMAND_STEP		0x10

/* A face record: model_face_t and a pad of PAD_BYTES. */
#define FACE_BYTES		24
/* An attribute record and its fields. */
#define ATTRIBUTE_BYTES		16
#define AT_CTRL			0
#define AT_COLR			2
#define AT_OPTIONS		4
#define AT_PLANE		5
#define AT_TEXTURE		6
#define AT_GRDA			8
#define AT_PMOD			10
/* The option bits, and the plane's: none of them bit 0, but the depth rule's two. */
#define BITS_DEPTH		0x03
#define BIT_TEXTURE		0x10
#define BIT_LIGHT		0x20
#define BIT_CUE			0x40
#define BIT_NEAR_CLIP		0x80
#define BIT_GOURAUD		0x08
#define BIT_DOUBLE		0x02
/* A texture record: a pad word, then CMDSRCA's and CMDSIZE's. */
#define TEXTURE_BYTES		6
#define TEXTURE_WORDS_AT	2
/* What the pads hold. */
#define PAD_BYTE		0x5A
/* The Gouraud tables a model's faces can number, from the given first one, and the colour of level 0. */
#define GOURAUD_TABLES		16
#define GOURAUD_COLOR		0xC000
#define GOURAUD_COLORS		32

static const model_attribute_layout_t _layout = {
	.plane_at = AT_PLANE,
	.plane_double = BIT_DOUBLE,
	.options_at = AT_OPTIONS,
	.depth_mask = BITS_DEPTH,
	.texture = BIT_TEXTURE,
	.light = BIT_LIGHT,
	.depth_cue = BIT_CUE,
	.near_clip = BIT_NEAR_CLIP,
	.texture_at = AT_TEXTURE,
	.ctrl_at = AT_CTRL,
	.pmod_at = AT_PMOD,
	.colr_at = AT_COLR,
	.grda_at = AT_GRDA,
	.gouraud = BIT_GOURAUD
};

static fix16_vec3_t _points[POINTS_MAX];
static fix16_vec3_t _normals[POINTS_MAX];
static uint8_t _levels[POINTS_MAX];
static uint16_t _tables[GOURAUD_TABLES * MODEL_DEPTH_CUE_TABLE_WORDS];
static model_point_t _placed[POINTS_MAX];
static uint8_t _faces[FACES_MAX * FACE_BYTES] __attribute__((aligned(4)));
static uint8_t _attributes[FACES_MAX * ATTRIBUTE_BYTES] __attribute__((aligned(4)));
static uint8_t _textures[TEXTURES_MAX * TEXTURE_BYTES] __attribute__((aligned(4)));

static struct {
	uint16_t words[COMMANDS_MAX][COMMAND_WORDS];
	uint16_t keys[COMMANDS_MAX];
	uint32_t puts[COMMANDS_MAX];
	uint32_t count;
} _list;

/* The second drawing, in parts: smaller than MODEL_PART_FACES, so that a face that takes the depth before it starts one. */
#define PART_FACES		5
#define PART_POINTS		7
/* Its commands, ROW_BYTES apart, their key and number past the table; the first one's number. */
#define ROW_KEY			18
#define ROW_WORDS		22
#define ROW_BYTES		(ROW_WORDS * 2)
#define ROW_NUMBER		65500

typedef struct {
	uint16_t words[COMMANDS_MAX][ROW_WORDS] __attribute__((aligned(4)));
	uint32_t puts[COMMANDS_MAX];
	uint32_t count;
	uint32_t points;
	uint32_t faces;
	uint32_t next;
	uint32_t wrong;		/* calls out of their order */
	bool in_part;
} parts_t;

static parts_t _parts;

static bool
_part_next(void *list, model_part_t *part)
{
	parts_t * const p = list;
	const uint32_t points_parts = (p->points + PART_POINTS - 1) / PART_POINTS;

	p->wrong += p->in_part ? 1 : 0;	/* the part before had no row */
	*part = (model_part_t){ 0 };
	if (p->next < points_parts) {
		part->points_first = p->next * PART_POINTS;
		part->points_count = p->points - part->points_first;
		part->points_count = (part->points_count < PART_POINTS) ? part->points_count : PART_POINTS;
	} else {
		part->faces_first = (p->next - points_parts) * PART_FACES;
		if (part->faces_first >= p->faces) {
			return false;
		}
		part->faces_count = p->faces - part->faces_first;
		part->faces_count = (part->faces_count < PART_FACES) ? part->faces_count : PART_FACES;
	}
	p->next++;
	p->in_part = true;

	return true;
}

static bool
_part_row(void *list, uint32_t commands, model_row_t *row)
{
	parts_t * const p = list;

	p->wrong += p->in_part ? 0 : 1;
	p->in_part = false;
	*row = (model_row_t){ .command = p->words[p->count], .bytes = ROW_BYTES, .key_word = ROW_KEY,
		.number = ROW_NUMBER + p->count };
	p->count += commands;

	return true;
}

static void
_part_put(void *list, uint16_t *command)
{
	parts_t * const p = list;

	p->puts[(command - p->words[0]) / ROW_WORDS]++;
}

/* The model drawn again in parts, and what of it isn't as _list has it. */
static uint32_t
_parts_differ(const model_t *model, const model_view_t *view, const model_window_t *window)
{
	const model_list_t list = { .take = NULL, .put = _part_put, .list = &_parts, .next = _part_next, .row = _part_row,
		.window = window };
	uint32_t differ = 0;

	memset(&_parts, 0, sizeof(_parts));
	_parts.points = (view->gouraud != NULL) ? model->points_count : 0;
	_parts.faces = model->faces_count;
	for (uint32_t n = 0; n < COMMANDS_MAX; n++) {
		for (uint32_t w = 0; w < COMMAND_WORDS; w++) {
			_parts.words[n][w] = (uint16_t)(COMMAND_BASE + (COMMAND_STEP * n) + w);
		}
	}
	model_faces_draw(model, view, &list);

	differ += _parts.wrong + ((_parts.count != _list.count) ? 1 : 0);
	for (uint32_t n = 0; n < _list.count; n++) {
		const int16_t x = (int16_t)_list.words[n][MODEL_WORD_XA];
		const int16_t y = (int16_t)_list.words[n][MODEL_WORD_XA + 1];
		const bool out = (window == NULL) || (x < window->left) || (x > window->right) || (y < window->top) ||
		    (y > window->bottom);

		differ += (memcmp(_parts.words[n], _list.words[n], sizeof(_list.words[n])) != 0) ? 1 : 0;
		differ += (_parts.words[n][ROW_KEY] != _list.keys[n]) ? 1 : 0;
		differ += (_parts.words[n][ROW_KEY + 1] != (uint16_t)(ROW_NUMBER + n + 1)) ? 1 : 0;
		differ += (_parts.puts[n] != (out ? 1U : 0U)) ? 1 : 0;
	}

	return differ;
}

static void
_word_set(uint8_t *record, uint32_t at, uint16_t value)
{
	memcpy(record + at, &value, sizeof(value));
}

static uint16_t *
_take(void *list, uint16_t key)
{
	(void)list;
	if (_list.count >= COMMANDS_MAX) {
		printf("FAIL more than %d commands\n", COMMANDS_MAX);
		return _list.words[COMMANDS_MAX - 1];
	}
	_list.keys[_list.count] = key;

	return _list.words[_list.count++];
}

static void
_put(void *list, uint16_t *command)
{
	(void)list;
	for (uint32_t n = 0; n < _list.count; n++) {
		if (_list.words[n] == command) {
			_list.puts[n]++;
		}
	}
}

static int
_read(const char *word)
{
	char got[32];

	if (scanf("%31s", got) != 1) {
		return 0;
	}
	if (strcmp(got, word) != 0) {
		printf("FAIL expected %s, read %s\n", word, got);
		return 0;
	}

	return 1;
}

static int
_count(const char *word, uint32_t max, uint32_t *count)
{
	if (!_read(word) || (scanf("%" SCNu32, count) != 1) || (*count > max)) {
		printf("FAIL %s: no count, or more than %" PRIu32 "\n", word, max);
		return 0;
	}

	return 1;
}

int
main(void)
{
	char first[32];

	while (scanf("%31s", first) == 1) {
		int64_t m[12];
		int64_t projection, distance, whole, cull, near, near_clip_shift, far, least_z;
		int64_t near_whole, near_clip_fraction, window_given, left, top, right, bottom;
		int64_t light_given, lx, ly, lz, light_tables;
		int64_t cue_given, cue_near, cue_range, cue_levels, cue_table, cue_last;
		int64_t gouraud_given, gx, gy, gz, gouraud_first;
		int64_t own, transposed;
		uint32_t points, faces, attributes, textures;

		if (strcmp(first, "matrix") != 0) {
			printf("FAIL expected matrix, read %s\n", first);
			return 1;
		}
		for (int k = 0; k < 12; k++) {
			if (scanf("%" SCNd64, &m[k]) != 1) {
				return 1;
			}
		}
		if (!_read("transposed") || (scanf("%" SCNd64, &transposed) != 1)) {
			return 1;
		}
		if (!_read("view") || (scanf("%" SCNd64 " %" SCNd64 " %" SCNd64 " %" SCNd64 " %" SCNd64 " %" SCNd64 " %" SCNd64
		    " %" SCNd64, &projection, &distance, &whole, &cull, &near, &near_clip_shift, &far, &least_z) != 8)) {
			return 1;
		}
		if (!_read("limits") || (scanf("%" SCNd64 " %" SCNd64 " %" SCNd64 " %" SCNd64 " %" SCNd64 " %" SCNd64 " %" SCNd64,
		    &near_whole, &near_clip_fraction, &window_given, &left, &top, &right, &bottom) != 7)) {
			return 1;
		}
		if (!_read("light") || (scanf("%" SCNd64 " %" SCNd64 " %" SCNd64 " %" SCNd64 " %" SCNd64, &light_given, &lx, &ly, &lz,
		    &light_tables) != 5)) {
			return 1;
		}
		if (!_read("cue") || (scanf("%" SCNd64 " %" SCNd64 " %" SCNd64 " %" SCNd64 " %" SCNd64 " %" SCNd64, &cue_given,
		    &cue_near, &cue_range, &cue_levels, &cue_table, &cue_last) != 6)) {
			return 1;
		}
		if (!_read("gouraud") || (scanf("%" SCNd64 " %" SCNd64 " %" SCNd64 " %" SCNd64 " %" SCNd64, &gouraud_given, &gx,
		    &gy, &gz, &gouraud_first) != 5)) {
			return 1;
		}
		if (!_read("stride") || (scanf("%" SCNd64, &own) != 1)) {
			return 1;
		}

		if (!_count("points", POINTS_MAX, &points)) {
			return 1;
		}
		for (uint32_t k = 0; k < points; k++) {
			int64_t x, y, z;

			if (scanf("%" SCNd64 " %" SCNd64 " %" SCNd64, &x, &y, &z) != 3) {
				return 1;
			}
			_points[k] = (fix16_vec3_t){ .x = (fix16_t)x, .y = (fix16_t)y, .z = (fix16_t)z };
			if (gouraud_given) {
				if (scanf("%" SCNd64 " %" SCNd64 " %" SCNd64, &x, &y, &z) != 3) {
					return 1;
				}
				_normals[k] = (fix16_vec3_t){ .x = (fix16_t)x, .y = (fix16_t)y, .z = (fix16_t)z };
			}
		}

		memset(_faces, PAD_BYTE, sizeof(_faces));
		if (!_count("faces", FACES_MAX, &faces)) {
			return 1;
		}
		for (uint32_t k = 0; k < faces; k++) {
			int64_t nx, ny, nz, a, b, c, d;
			model_face_t face;

			if (scanf("%" SCNd64 " %" SCNd64 " %" SCNd64 " %" SCNd64 " %" SCNd64 " %" SCNd64 " %" SCNd64, &nx, &ny, &nz,
			    &a, &b, &c, &d) != 7) {
				return 1;
			}
			face = (model_face_t){
				.normal = { .x = (fix16_t)nx, .y = (fix16_t)ny, .z = (fix16_t)nz },
				.corners = { (uint16_t)a, (uint16_t)b, (uint16_t)c, (uint16_t)d }
			};
			memcpy(&_faces[k * FACE_BYTES], &face, sizeof(face));
		}

		memset(_attributes, PAD_BYTE, sizeof(_attributes));
		if (!_count("attributes", FACES_MAX, &attributes)) {
			return 1;
		}
		for (uint32_t k = 0; k < attributes; k++) {
			int64_t plane, options, texture, pmod, colr, grda, ctrl;
			uint8_t * const record = &_attributes[k * ATTRIBUTE_BYTES];

			if (scanf("%" SCNd64 " %" SCNd64 " %" SCNd64 " %" SCNd64 " %" SCNd64 " %" SCNd64 " %" SCNd64, &plane, &options,
			    &texture, &pmod, &colr, &grda, &ctrl) != 7) {
				return 1;
			}
			record[AT_PLANE] = (uint8_t)plane;
			record[AT_OPTIONS] = (uint8_t)options;
			_word_set(record, AT_TEXTURE, (uint16_t)texture);
			_word_set(record, AT_PMOD, (uint16_t)pmod);
			_word_set(record, AT_COLR, (uint16_t)colr);
			_word_set(record, AT_GRDA, (uint16_t)grda);
			_word_set(record, AT_CTRL, (uint16_t)ctrl);
		}

		memset(_textures, PAD_BYTE, sizeof(_textures));
		if (!_count("textures", TEXTURES_MAX, &textures)) {
			return 1;
		}
		for (uint32_t k = 0; k < textures; k++) {
			int64_t srca, size;

			if (scanf("%" SCNd64 " %" SCNd64, &srca, &size) != 2) {
				return 1;
			}
			_word_set(&_textures[k * TEXTURE_BYTES], TEXTURE_WORDS_AT, (uint16_t)srca);
			_word_set(&_textures[k * TEXTURE_BYTES], TEXTURE_WORDS_AT + sizeof(uint16_t), (uint16_t)size);
		}
		if (!_read("draw")) {
			return 1;
		}

		const fix16_mat43_t matrix = {
			.rotation = { .row = {
				{ .x = (fix16_t)m[0], .y = (fix16_t)m[1], .z = (fix16_t)m[2] },
				{ .x = (fix16_t)m[3], .y = (fix16_t)m[4], .z = (fix16_t)m[5] },
				{ .x = (fix16_t)m[6], .y = (fix16_t)m[7], .z = (fix16_t)m[8] }
			} },
			.translation = { .x = (fix16_t)m[9], .y = (fix16_t)m[10], .z = (fix16_t)m[11] }
		};
		const fix16_vec3_t light = { .x = (fix16_t)lx, .y = (fix16_t)ly, .z = (fix16_t)lz };
		const model_depth_cue_t cue = {
			.near = cue_near,
			.range_log2 = (uint32_t)cue_range,
			.levels_log2 = (uint32_t)cue_levels,
			.table = (uint16_t)cue_table,
			.last_key_top = (cue_last != 0)
		};
		const model_t model = {
			.points = _points,
			.points_count = points,
			.faces = _faces,
			.faces_count = faces,
			.face_bytes = FACE_BYTES,
			.attributes = _attributes,
			.attribute_bytes = own ? ATTRIBUTE_BYTES : 0,
			.layout = &_layout,
			.textures = _textures,
			.texture_bytes = TEXTURE_BYTES,
			.texture_words_at = TEXTURE_WORDS_AT,
			.normals = gouraud_given ? _normals : NULL
		};
		const fix16_vec3_t gouraud_light = { .x = (fix16_t)gx, .y = (fix16_t)gy, .z = (fix16_t)gz };
		uint16_t gouraud_colors[GOURAUD_COLORS];
		model_gouraud_t gouraud = {
			.light = &gouraud_light,
			.colors = gouraud_colors,
			.levels = _levels,
			.tables = _tables,
			.first = (uint16_t)gouraud_first
		};
		const model_window_t window = { (int16_t)left, (int16_t)top, (int16_t)right, (int16_t)bottom };
		const model_view_t view = {
			.matrix = &matrix,
			.rotation_transposed = (transposed != 0),
			.projection = (model_projection_t)projection,
			.distance = (fix16_t)distance,
			.distance_whole = (whole != 0),
			.cull = (model_cull_t)cull,
			.near = (fix16_t)near,
			.near_clip_shift = (uint32_t)near_clip_shift,
			.near_whole = (near_whole != 0),
			.near_clip_fraction = (near_clip_fraction != 0),
			.far = far,
			.near_clip_window = window_given ? &window : NULL,
			.light = light_given ? &light : NULL,
			.light_tables = (uint16_t)light_tables,
			.depth_cue = cue_given ? &cue : NULL,
			.gouraud = gouraud_given ? &gouraud : NULL,
			.least_z = (fix16_t)least_z,
			.placed = _placed
		};
		const model_list_t list = { .take = _take, .put = _put, .list = NULL };

		for (uint32_t i = 0; i < GOURAUD_COLORS; i++) {
			gouraud_colors[i] = (uint16_t)(GOURAUD_COLOR + i);
		}
		memset(_tables, PAD_BYTE, sizeof(_tables));
		memset(_placed, PAD_BYTE, sizeof(_placed));
		for (uint32_t n = 0; n < COMMANDS_MAX; n++) {
			for (uint32_t w = 0; w < COMMAND_WORDS; w++) {
				_list.words[n][w] = (uint16_t)(COMMAND_BASE + (COMMAND_STEP * n) + w);
			}
			_list.puts[n] = 0;
		}
		_list.count = 0;

		model_draw(&model, &view, &list);

		for (uint32_t k = 0; k < points; k++) {
			printf("P %" PRIu32 " %08" PRIX32 " %08" PRIX32 " %08" PRIX32 " %04X %04X\n", k, (uint32_t)_placed[k].view.x,
			    (uint32_t)_placed[k].view.y, (uint32_t)_placed[k].view.z, (unsigned int)(uint16_t)_placed[k].x,
			    (unsigned int)(uint16_t)_placed[k].y);
		}
		for (uint32_t n = 0; n < _list.count; n++) {
			printf("C %04X", (unsigned int)_list.keys[n]);
			for (uint32_t w = 0; w < COMMAND_WORDS; w++) {
				printf(" %04X", (unsigned int)_list.words[n][w]);
			}
			printf(" %" PRIu32 "\n", _list.puts[n]);
		}
		if (gouraud_given) {
			printf("G %" PRIu32, gouraud.count);
			for (uint32_t w = 0; w < (GOURAUD_TABLES * MODEL_DEPTH_CUE_TABLE_WORDS); w++) {
				printf(" %04X", (unsigned int)_tables[w]);
			}
			printf("\n");
		}
		/* The levels and the tables made again, the same: the parts work the points' out before any face. */
		uint16_t tables[GOURAUD_TABLES * MODEL_DEPTH_CUE_TABLE_WORDS];

		memcpy(tables, _tables, sizeof(tables));
		memset(_tables, PAD_BYTE, sizeof(_tables));
		memset(_levels, PAD_BYTE, sizeof(_levels));
		printf("F %d\n", model_points_place(&model, &view) ? 1 : 0);

		uint32_t differ = _parts_differ(&model, &view, window_given ? &window : NULL);

		differ += (memcmp(tables, _tables, sizeof(tables)) != 0) ? 1 : 0;
		printf("S %" PRIu32 "\n", differ);
		printf("end\n");
	}

	return 0;
}
