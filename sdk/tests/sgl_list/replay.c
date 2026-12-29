/**
 *    Name:         replay.c
 *    Description:  libsgl's VDP1 list against spec/sgl/records/list_*.txt (#18, #271): runs the cases
 *                  sgl_list.py writes, on the PC (SGL_HOST_TEST) or on the Saturn, and prints what differs and
 *                  how much was compared
 *    Version:      0.8.0
 *    Created:      30-11-2026
 *    Modified:     02-12-2026 (0.2.0: slDispSpriteHV's turn through the coordinate limits, #401)
 *                  07-12-2026 (0.2.1: replay_reset puts slInitSystem's screen distance back too, as slPerspective
 *                  is replayed, #506)
 *                  07-12-2026 (0.3.0: each file's texture table, SpriteBuf cleared where a program starts, a frame
 *                  sent as slSynch sends it, #509, #511)
 *                  07-12-2026 (0.4.0: replay_vram_last, the 16th word VDP1 VRAM holds, #509)
 *                  15-12-2026 (0.5.0: replay_faces, each face its own model, and VDP1 VRAM's words about
 *                  slSetDepthTbl's tables, #543, #544, #545, #546)
 *                  25-12-2026 (0.6.0: replay_faces' faces with an ATTR of their own, replay_face_own_t, #508)
 *                  29-12-2026 (0.7.0: replay_face_function, the faces drawn by slPutPolygonS and slPutPolygonX too,
 *                  #1056)
 *                  29-12-2026 (0.8.0: 64 faces a frame, a face with Single_Plane, and replay_faces_before, the list's
 *                  order, #1056)
 *    Author:       Sebastian Toyos
 *
 *    On the PC the list goes to an array, and each frame is the two functions slSynch and the V-blank-out call.
 *    On the Saturn the cases use slInitSystem and slSynch, and the tables are read back from VDP1 VRAM once the
 *    SCU's transfer has ended. Each file of records ends with a line of its counts, which sgl_list.py
 *    compares with the ones in spec/, so a run that does less than its records have fails.
 */

#include <string.h>

#include "replay.h"
#include "sgl_internal.h"
#include "list_internal.h"

/* The records' program (system.md's m224): TV_320x224, a frame count of 1 and 8 frames before the cases. */
#define TEST_TV_320X224		0x0000
#define TEST_WIDTH		320
#define TEST_HEIGHT		224
/* slInitSystem's screen distance with 320 dots across: 160.0 (system.md, MsScreenDist). */
#define TEST_SCREEN_DIST	((TEST_WIDTH / 2) * SGL_FIXED_ONE)
#define TEST_FRAMES		1
#define TEST_WARM_UP		8

#define TABLE_WORDS		16
#define TABLE_FIRST		3
#define CTRL_END		0x8000
#define WORD_COLOR		3
#define WORD_GRDA		14

#define RETURNS_MAX		512
/* How many values a sweep tries before a frame: fewer than MaxPolygons and MaxVertices allow. */
#define SWEEP_FRAME		500

#ifdef SGL_HOST_TEST
#define DIFFS_MAX		1000000
#define VRAM_BYTES		0x80000
#define VRAM_START		0x25C00000UL

sgl_system_t _sgl_system;
FIXED MsScreenDist;
static uint16_t _vram[VRAM_BYTES / sizeof(uint16_t)];

void
_sgl_host_write16(uint32_t address, uint16_t value)
{
	if ((address < VRAM_START) || (address >= (VRAM_START + VRAM_BYTES))) {
		printf("DIFF a write to %08X, outside VDP1 VRAM\n", (unsigned)address);
		return;
	}
	_vram[(address - VRAM_START) / sizeof(uint16_t)] = value;
}

static uint16_t
_word(uint32_t table, uint32_t word)
{
	return _vram[table * TABLE_WORDS + word];
}

/* A word of VDP1 VRAM by its byte offset. */
static volatile uint16_t *
_vram_at(uint32_t offset)
{
	return &_vram[offset / sizeof(uint16_t)];
}
#else
#include <janus.h>

/* The serial output is slow: the first differences are enough to see what is wrong. */
#define DIFFS_MAX		40
#define DMA_LEVEL		1

static uint16_t
_word(uint32_t table, uint32_t word)
{
	return ((volatile uint16_t *)VDP1_VRAM(0))[table * TABLE_WORDS + word];
}

static volatile uint16_t *
_vram_at(uint32_t offset)
{
	return (volatile uint16_t *)VDP1_VRAM(offset);
}
#endif

/* replay_faces' frame: no more faces than the records draw in one, list_near_key.txt's "key" lines; the rest draw
 * sgl_list.py's FACES_FRAME. */
#define FACES_MAX		64
#define FACE_CORNERS		4
/* SGL's ATTRIBUTE as the records' heads give it (CMDPMOD 00E8): sprPolygon's bits 30 and 31 in atrb's 6 and 7 and
 * its low bits in dir, SPR_ATTRIBUTE's rule (sl_def_macros.h, interface.json's sentence). */
#define FACE_ATRB		((uint16_t)(CL32KRGB | ((sprPolygon >> SPR_ATTR_ATRB_SHIFT) & SPR_ATTR_ATRB_MASK)))
#define FACE_DIR		((uint16_t)(sprPolygon & SPR_ATTR_DIR_MASK))

static struct {
	const char *file;
	const char *name;
	uint32_t frame;		/* of the case */
	uint32_t returned;
	uint8_t returns[RETURNS_MAX];
	uint32_t cases;
	uint32_t commands;
	uint32_t words;
	uint32_t ends;
	uint32_t colors;
	uint32_t values;	/* what calls returned */
	uint32_t diffs;
	uint32_t printed;
} _replay;

static bool
_diff(void)
{
	_replay.diffs++;
	_replay.printed++;

	if (_replay.printed > DIFFS_MAX) {
		return false;
	}

	printf("DIFF %s %s, frame %u: ", _replay.file, _replay.name, (unsigned)_replay.frame - 1);

	return true;
}

void
replay_file(const char *name, const TEXTURE *textures, uint32_t count)
{
	for (uint32_t k = 0; k < count; k++) {
		replay_textures[k] = textures[k];
	}
	_replay.file = name;
	_replay.cases = _replay.commands = _replay.words = _replay.ends = 0;
	_replay.colors = _replay.values = _replay.diffs = 0;
	_replay.frame = 1;
	replay_quiet();
	replay_program_start();
}

/* A program of the records' starts: SpriteBuf as the program found it (cleared before slInitSystem), and
 * slInitSystem's list, window, near plane and screen distance (replay_reset). */
void
replay_program_start(void)
{
	replay_work_clear();
	replay_reset();
}

/* slInitSystem's window, near plane and screen distance (MsScreenDist, slPerspective's) back, between two states
 * of the records that are each their own program. The distance is set where slSynch takes it from, as a program
 * that writes MsScreenDist doesn't change it (system.md). */
void
replay_reset(void)
{
	_sgl_list_init(TEST_WIDTH, TEST_HEIGHT);
	_sgl_system.screen_dist = TEST_SCREEN_DIST;
	MsScreenDist = TEST_SCREEN_DIST;
}

/* The 16th word of count tables from first as VDP1 VRAM holds it before a frame: mark with the table's number in
 * its low byte, or 0 with a mark of 0, which is what the records' VRAM held there (sprite.md). */
void
replay_vram_last(uint32_t first, uint32_t count, uint16_t mark)
{
	for (uint32_t table = first; table < (first + count); table++) {
		const uint16_t value = mark ? (uint16_t)(mark | table) : 0;
#ifdef SGL_HOST_TEST
		_vram[table * TABLE_WORDS + TABLE_WORDS - 1] = value;
#else
		((volatile uint16_t *)VDP1_VRAM(0))[table * TABLE_WORDS + TABLE_WORDS - 1] = value;
#endif
	}
}

void
replay_file_end(void)
{
	printf("FILE %s cases %u commands %u words %u ends %u colors %u values %u diffs %u\n", _replay.file,
	    (unsigned)_replay.cases, (unsigned)_replay.commands, (unsigned)_replay.words, (unsigned)_replay.ends,
	    (unsigned)_replay.colors, (unsigned)_replay.values, (unsigned)_replay.diffs);
}

void
replay_case(const char *name)
{
	_replay.name = name;
	_replay.frame = 0;
	_replay.returned = 0;
	_replay.cases++;
	slUnitMatrix(CURRENT);
}

void
replay_quiet(void)
{
	replay_frame();
	replay_frame();
}

void
replay_returned(int value)
{
	if (_replay.returned < RETURNS_MAX) {
		_replay.returns[_replay.returned] = (uint8_t)(value != 0);
	}
	_replay.returned++;
}

void
replay_frame(void)
{
#ifdef SGL_HOST_TEST
	_sgl_list_close();
	_sgl_list_send();
	_sgl_list_upload();
#else
	slSynch();
	scu_dma_level_wait(DMA_LEVEL);
#endif
	_replay.frame++;
}

void
replay_returns(const char *expected, bool compared)
{
	if (compared) {
		/* A digit for each value, with spaces between them. */
		const uint32_t count = ((uint32_t)strlen(expected) + 1) / 2;

		if ((count != _replay.returned) && _diff()) {
			printf("%u values returned where the record has %u\n", (unsigned)_replay.returned, (unsigned)count);
		}
		for (uint32_t k = 0; (k < count) && (k < _replay.returned); k++) {
			_replay.values++;
			if ((_replay.returns[k] != (expected[k * 2] - '0')) && _diff()) {
				printf("call %u returned %u where the record has %c\n", (unsigned)k + 1, _replay.returns[k],
				    expected[k * 2]);
			}
		}
	}
	_replay.returned = 0;
}

void
replay_command(uint32_t table, const replay_command_t *expected)
{
	_replay.commands++;
	for (uint32_t k = 0; k < REPLAY_WORDS; k++) {
		if ((expected->mask & (1U << k)) == 0) {
			continue;
		}
		_replay.words++;

		const uint16_t word = _word(table, k);

		if ((word != expected->words[k]) && _diff()) {
			printf("table %u word %u is %04X where the record has %04X\n", (unsigned)table, (unsigned)k, word,
			    expected->words[k]);
		}
	}
}

void
replay_end(uint32_t table)
{
	_replay.ends++;

	const uint16_t word = _word(table, 0);

	if ((word != CTRL_END) && _diff()) {
		printf("table %u starts with %04X where the record has END\n", (unsigned)table, word);
	}
}

void
replay_colors(uint32_t count, const uint16_t *expected)
{
	for (uint32_t k = 0; k < count; k++) {
		_replay.colors++;

		const uint16_t word = _word(TABLE_FIRST + k, WORD_COLOR);

		if ((word != expected[k]) && _diff()) {
			printf("command %u is %04X's where the record has %04X's\n", (unsigned)k + 1, word, expected[k]);
		}
	}
	replay_end(TABLE_FIRST + count);
}

void
replay_value(replay_call_t call, FIXED value, int expected)
{
	_replay.values++;

	const int returned = call(value);

	if ((returned != expected) && _diff()) {
		printf("%08X returned %d where the record has %d\n", (unsigned)value, returned, expected);
	}
	if ((_replay.values % SWEEP_FRAME) == 0) {
		replay_frame();
	}
}

void
replay_sweep(replay_call_t call, FIXED first, FIXED step, uint32_t count, uint32_t runs, const FIXED (*run)[2])
{
	for (uint32_t k = 0; k < count; k++) {
		const FIXED value = (FIXED)((uint32_t)first + k * (uint32_t)step);
		int expected = 0;

		for (uint32_t r = 0; r < runs; r++) {
			expected |= (value >= run[r][0]) && (value <= run[r][1]);
		}
		replay_value(call, value, expected);
	}
}

/* The sprite of list_turns.txt's and list_sines.txt's readings (replay_turns_setup). */
static struct {
	uint16_t texno;
	uint16_t dir;
	FIXED scale_x;
	FIXED scale_y;
	FIXED z;
	FIXED limit_x;
	FIXED limit_y;
	uint16_t angle;
	uint32_t calls;
} _turn;

void
replay_turns_setup(uint16_t texno, FIXED scale_x, FIXED scale_y, uint16_t dir, FIXED z, FIXED limit_x, FIXED limit_y)
{
	_turn.texno = texno;
	_turn.scale_x = scale_x;
	_turn.scale_y = scale_y;
	_turn.dir = dir;
	_turn.z = z;
	_turn.limit_x = limit_x;
	_turn.limit_y = limit_y;
}

/* One call at (x, y); a frame every SWEEP_FRAME calls, as a sweep's, so the list never fills. */
static int
_turn_call(FIXED x, FIXED y)
{
	FIXED pos[5] = { x, y, _turn.z, _turn.scale_x, _turn.scale_y };
	SPR_ATTR attr = { _turn.texno, 0, 0, 0, _turn.dir };
	const int returned = slDispSpriteHV(pos, &attr, (ANGLE)_turn.angle);

	_turn.calls++;
	if ((_turn.calls % SWEEP_FRAME) == 0) {
		replay_frame();
	}

	return returned;
}

/* The last value of one coordinate, from 0 (inside) towards outside, that returns 1, found by halving. */
static FIXED
_turn_edge(bool across, FIXED outside)
{
	int64_t inside = 0;
	int64_t out = outside;

	while ((out - inside > 1) || (inside - out > 1)) {
		const int64_t middle = inside + (out - inside) / 2;

		if (across ? _turn_call((FIXED)middle, 0) : _turn_call(0, (FIXED)middle)) {
			inside = middle;
		} else {
			out = middle;
		}
	}

	return (FIXED)inside;
}

/* Two dots past each limit is outside for any turn of a sprite whose sides are a dot or two. */
#define TURN_OUTSIDE	(2 * 65536)

/* The side past the limit's far end shows a positive value, the near end's a negative one; *both is set when the
 * two show one. */
static FIXED
_turn_value(bool across, FIXED limit, bool *both)
{
	const FIXED up = limit - _turn_edge(across, limit + TURN_OUTSIDE);
	const FIXED down = -limit - _turn_edge(across, -limit - TURN_OUTSIDE);

	*both = (up != 0) && (down != 0);

	return up + down;
}

static void
_turn_read(uint16_t angle, FIXED *cosine, FIXED *sine, bool *both)
{
	bool across_both;
	bool down_both;

	_turn.angle = angle;
	*cosine = _turn_value(true, _turn.limit_x, &across_both);
	*sine = _turn_value(false, _turn.limit_y, &down_both);
	*both = across_both || down_both;
}

void
replay_turn(uint16_t angle, FIXED cosine, FIXED sine)
{
	FIXED c;
	FIXED s;
	bool both;

	_turn_read(angle, &c, &s, &both);
	_replay.values += 2;
	if (both && _diff()) {
		printf("angle %04X: both sides of an axis show a value\n", angle);
	}
	if (((c != cosine) || (s != sine)) && _diff()) {
		printf("angle %04X gives %ld %ld where the record has %ld %ld\n", angle, (long)c, (long)s, (long)cosine,
		    (long)sine);
	}
}

void
replay_turn_sizes(uint16_t angle, FIXED cosine, FIXED sine)
{
	_turn.angle = angle;
	const FIXED c = _turn.limit_x - _turn_edge(true, _turn.limit_x + TURN_OUTSIDE);
	const FIXED s = _turn.limit_y - _turn_edge(false, _turn.limit_y + TURN_OUTSIDE);

	_replay.values += 2;
	if (((c != cosine) || (s != sine)) && _diff()) {
		printf("angle %04X gives sizes %ld %ld where the record has %ld %ld\n", angle, (long)c, (long)s,
		    (long)cosine, (long)sine);
	}
}

/* Each face's own model, kept until the frame is drawn (sprite.md, "When SGL reads a model"). */
static POINT _face_points[FACES_MAX][FACE_CORNERS];
static POLYGON _face_polygons[FACES_MAX];
static ATTR _face_attributes[FACES_MAX];
static PDATA _face_models[FACES_MAX];

/* A face's command compared, with the bits of its CMDGRDA the record doesn't give taken from the table itself. */
static void
_face_command(uint32_t table, const replay_face_t *face)
{
	replay_command_t expected = face->expected;

	if ((face->own != NULL) && ((expected.mask >> WORD_GRDA) & 1)) {
		expected.words[WORD_GRDA] |= (uint16_t)(_word(table, WORD_GRDA) & ~face->own->grda_mask);
	}
	replay_command(table, &expected);
}

/* slPutPolygonX's: the first entry of its Gouraud tables, and the bytes of levels a vertex takes (slInitGouraud). */
#define GOURAUD_FIRST		0xE000
#define LEVELS_PER_FACE	FACE_CORNERS

static replay_function_t _face_function = REPLAY_POLYGON;
/* One normal for every vertex of every face: they are all the same, and each disc's memory is short (polygon.c,
 * slInitGouraud's 8 KB, which only the discs that call replay_face_function with Gouraud link). */
static VECTOR _face_normals[FACE_CORNERS] = {
	{ 0, 0, -SGL_FIXED_ONE }, { 0, 0, -SGL_FIXED_ONE }, { 0, 0, -SGL_FIXED_ONE }, { 0, 0, -SGL_FIXED_ONE }
};
static XPDATA _face_shaded_models[FACES_MAX];
static GOURAUDTBL _face_tables[FACES_MAX];
static uint8_t _face_levels[FACES_MAX * LEVELS_PER_FACE];
static FIXED _face_light[XYZ] = { 0, 0, SGL_FIXED_ONE };

void
replay_face_function(replay_function_t function)
{
	_face_function = function;
	if (function == REPLAY_POLYGON_X_GOURAUD) {
		slInitGouraud(_face_tables, FACES_MAX, GOURAUD_FIRST, _face_levels);
	}
}

/* The face k, built in _face_models[k], drawn by _face_function. */
static void
_face_draw(uint32_t k)
{
	if (_face_function == REPLAY_POLYGON) {
		replay_returned(slPutPolygon(&_face_models[k]));
		return;
	}
	if (_face_function == REPLAY_POLYGON_S) {
		replay_returned(slPutPolygonS(&_face_models[k]));
		return;
	}
	if (_face_function == REPLAY_POLYGON_X_GOURAUD) {
		_face_attributes[k].sort |= UseGouraud;
		_face_attributes[k].atrb |= CL_Gouraud;
		_face_attributes[k].gstb = (uint16_t)(GOURAUD_FIRST + k);
	}
	_face_shaded_models[k] = (XPDATA){ _face_points[k], FACE_CORNERS, &_face_polygons[k], 1, &_face_attributes[k],
	    _face_normals };
	slPutPolygonX(&_face_shaded_models[k], _face_light);
}

/* count faces drawn, each as its own model, and the frame: how many the records give a command. */
static uint32_t
_faces_frame(const replay_face_t *faces, uint32_t count, bool returned_one)
{
	uint32_t drawn = 0;

	for (uint32_t k = 0; (k < count) && (k < FACES_MAX); k++) {
		const replay_face_t * const face = &faces[k];

		for (uint32_t c = 0; c < FACE_CORNERS; c++) {
			for (uint32_t a = 0; a < XYZ; a++) {
				_face_points[k][c][a] = face->points[c][a];
			}
		}
		_face_polygons[k] = (POLYGON){ { face->normal[X], face->normal[Y], face->normal[Z] }, { 0, 1, 2, 3 } };
		_face_attributes[k] = (ATTR){ ((face->sort & REPLAY_SINGLE_PLANE) != 0) ? Single_Plane : Dual_Plane,
		    (uint8_t)face->sort, 0, FACE_ATRB, face->color, 0, FACE_DIR };
		if (face->own != NULL) {
			_face_attributes[k].texno = face->own->texno;
			_face_attributes[k].atrb = face->own->atrb;
			_face_attributes[k].gstb = face->own->gstb;
		}
		_face_models[k] = (PDATA){ _face_points[k], FACE_CORNERS, &_face_polygons[k], 1, &_face_attributes[k] };
		slPushMatrix();
		if (face->matrix != NULL) {
			slLoadMatrix((FIXED (*)[XYZ])(uintptr_t)face->matrix);
		} else {
			slUnitMatrix(CURRENT);
		}
		if ((face->own != NULL) && face->own->flat) {
			replay_returned(slDispPolygon(&_face_models[k], 1));
		} else {
			_face_draw(k);
		}
		slPopMatrix();
		drawn += (face->expected.mask != 0);
	}
	replay_frame();
	for (uint32_t k = 0; returned_one && (k < count) && (k < _replay.returned) && (k < RETURNS_MAX); k++) {
		_replay.values++;
		if ((_replay.returns[k] != 1) && _diff()) {
			printf("face %u (%04X) returned %u where the record has 1\n", (unsigned)k, faces[k].color,
			    _replay.returns[k]);
		}
	}
	replay_returns("", false);

	return drawn;
}

void
replay_faces_before(const replay_face_t *faces, uint32_t count, uint32_t before)
{
	const uint32_t drawn = _faces_frame(faces, count, true);

	_replay.values++;

	const uint16_t color = _word(TABLE_FIRST + before, WORD_COLOR);

	if ((color != faces[0].color) && _diff()) {
		printf("table %u has color %04X where the record has the first face's, %04X\n", (unsigned)(TABLE_FIRST + before),
		    color, faces[0].color);
	}
	for (uint32_t t = TABLE_FIRST; t < (TABLE_FIRST + count); t++) {
		for (uint32_t k = 0; k < count; k++) {
			if (_word(t, WORD_COLOR) == faces[k].color) {
				_face_command(t, &faces[k]);
				break;
			}
		}
	}
	replay_end(TABLE_FIRST + drawn);
}

void
replay_faces(const replay_face_t *faces, uint32_t count, bool by_order, bool returned_one)
{
	const uint32_t drawn = _faces_frame(faces, count, returned_one);
	uint32_t next = TABLE_FIRST;

	for (uint32_t k = 0; k < count; k++) {
		const replay_face_t * const face = &faces[k];
		uint32_t table = 0;

		if (by_order) {
			table = next++;
		} else {
			for (uint32_t t = TABLE_FIRST; t < (TABLE_FIRST + count); t++) {
				if ((_word(t, 0) & CTRL_END) != 0) {
					break;
				}
				if (_word(t, WORD_COLOR) == face->color) {
					table = t;
					break;
				}
			}
		}
		if (face->expected.mask == 0) {
			_replay.commands++;
			if ((table != 0) && _diff()) {
				printf("face %u (%04X) has table %u where the record has no command\n", (unsigned)k, face->color,
				    (unsigned)table);
			}
		} else if (table == 0) {
			_replay.commands++;
			if (_diff()) {
				printf("face %u (%04X) has no command where the record has one\n", (unsigned)k, face->color);
			}
		} else {
			_face_command(table, face);
		}
	}
	replay_end(TABLE_FIRST + drawn);
}

void
replay_matrix_turned(FIXED *matrix, FIXED x, FIXED y, FIXED z, ANGLE angle)
{
	slPushMatrix();
	slUnitMatrix(CURRENT);
	slTranslate(x, y, z);
	slRotX(angle);
	slGetMatrix((FIXED (*)[XYZ])matrix);
	slPopMatrix();
}

void
replay_vram_fill(uint32_t first, uint32_t last, uint16_t value)
{
	for (uint32_t offset = first; offset < last; offset += sizeof(uint16_t)) {
		*_vram_at(offset) = value;
	}
}

void
replay_vram_words(uint32_t first, uint32_t last, uint16_t value, uint32_t count, const uint32_t (*listed)[2])
{
	uint32_t k = 0;

	for (uint32_t offset = first; offset < last; offset += sizeof(uint16_t)) {
		const bool given = (k < count) && (listed[k][0] == offset);
		const uint16_t expected = given ? (uint16_t)listed[k][1] : value;
		const uint16_t word = *_vram_at(offset);

		_replay.words++;
		k += given;
		if ((word != expected) && _diff()) {
			printf("VDP1 VRAM %05X is %04X where the record has %04X\n", (unsigned)offset, word, expected);
		}
	}
	if ((k != count) && _diff()) {
		printf("%u of the record's %u words are outside %05X to %05X or out of order\n", (unsigned)(count - k),
		    (unsigned)count, (unsigned)first, (unsigned)last);
	}
}

void
replay_turns_all(void)
{
	for (uint32_t angle = 1; angle <= 0xFFFF; angle++) {
		FIXED c;
		FIXED s;
		bool both;

		_turn_read((uint16_t)angle, &c, &s, &both);
		printf("TURN %04X %ld %ld%s\n", (unsigned)angle, (long)c, (long)s, both ? " both" : "");
	}
}

int
main(void)
{
#ifdef SGL_HOST_TEST
	_sgl_system.textures = replay_textures;
	_sgl_system.width = TEST_WIDTH;
	_sgl_system.height = TEST_HEIGHT;
	replay_reset();
#else
	slInitSystem(TEST_TV_320X224, replay_textures, TEST_FRAMES);
	for (uint32_t k = 0; k < TEST_WARM_UP; k++) {
		slSynch();
	}
#endif
	replay_cases();
	printf("done\n");
#ifdef SGL_HOST_TEST
	return 0;
#else
	while (true) {
		slSynch();
	}
#endif
}
